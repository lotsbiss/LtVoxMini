// Host-side training only. The target uses the byte stream from save().
#include "corpus.h"
#include "ltg2p_features.h"

constexpr int NY=96, NF=LTG2P_NF, NV=LTG2P_NV, NQ=NF*NV, NC=252-NY;
struct Row {uint8_t x[NF],y;};
struct Node {
    int a=-1,b=-1,q=0,y=0;
    double gain=0;
    bool keep=false;
};
static vector<Node> nodes;
static vector<Row> rows[28];
static int roots[28],units[NY],freq[NQ],code[NQ],question[NC];
static vector<double> h;
static double entropy(const int *counts,const int *active,int ny,int n){
    double r=h[n];
    for(int j=0;j<ny;j++)r-=h[counts[active[j]]];
    return r;
}
static bool test(int q,const Row&r){return ltg2p_test(q/NV,q%NV,r.x[q/NV])!=0;}
// Build one binary entropy tree per center letter. Slots 28..31 on
// letter features are shared character groups, not individual letters.
static int grow(Row *a,Row*b,int depth){
    int n=int(b-a);
    int id=int(nodes.size());nodes.emplace_back();
    int counts[NY]{},active[NY],ny=0;
    for(Row *p=a;p<b;p++) if(!counts[p->y]++)active[ny++]=p->y;
    int y=int(max_element(counts,counts+NY)-counts);
    nodes[id].y=y;
    if(ny<=1||n<8||depth>=45)return id;
    double E=entropy(counts,active,ny,n), best=0;
    int q=-1;
    static int hist[NV][NY];
    for(int f=0;f<NF;f++){
        memset(hist,0,sizeof(hist));
        int sizes[NV]{};
        for(Row *p=a;p<b;p++){int v=p->x[f];hist[v][p->y]++;sizes[v]++;}
        int end=(f<=11||f==14||f==15)?NV:28;
        for(int v=28;v<end;v++)for(int z=1;z<28;z++)if(sizes[z] && ltg2p_test(f,v,z)){
            sizes[v]+=sizes[z];
            for(int j=0;j<ny;j++){int u=active[j]; hist[v][u]+=hist[z][u];}
        }
        for(int v=0;v<end;v++){
            int m=sizes[v];if(m<3||n-m<3)continue;
            double gain=E-h[m]-h[n-m];
            for(int j=0;j<ny;j++){
                int u=active[j], r=hist[v][u];
                gain+=h[r]+h[counts[u]-r];
            }
            if(gain>best+1e-8){best=gain;q=f*NV+v;}
        }
    }
    if(q<0 || best<1.5)return id;
    Row*mid=partition(a,b,[q](const Row&r){return test(q,r);});
    nodes[id].gain=best;
    nodes[id].q=q;
    int left=grow(a,mid,depth+1),right=grow(mid,b,depth+1);
    nodes[id].a=left;nodes[id].b=right;
    return id;
}
// Keep a subtree if its information gain exceeds its complexity cost.
static double prune(int id,double lambda){
    Node &p=nodes[id];if(p.a<0)return 0;
    double score=p.gain-lambda+prune(p.a,lambda)+prune(p.b,lambda);
    p.keep=score>1e-6 && (nodes[p.a].keep||nodes[p.b].keep||nodes[p.a].y!=nodes[p.b].y);
    return p.keep?score:0;
}
static void questions(int id){
    auto &p=nodes[id]; if(!p.keep)return;
    freq[p.q]++; questions(p.a); questions(p.b);
}
using Bytes=vector<unsigned char>;
static void emit(Bytes &out,int v){assert(v>=0&&v<256);out.push_back((unsigned char)v);}
static void u16(Bytes &out,int v){emit(out,v&255);emit(out,v>>8);}
// Preorder stream. 0..95 emit a leaf. Codes 96..251 index the most
// frequent questions; 252..255 prefix a ten-bit literal. A positive
// branch is either a leaf, or its byte length followed by its subtree.
// A negative branch follows inline and needs no separate length.
static void encode(Bytes &out,int id){
    auto &p=nodes[id];
    if(!p.keep){ emit(out,p.y);return;}
    int q=p.q;
    if(code[q]>=0) emit(out,code[q]);
    else {emit(out,252+(q>>8));emit(out,q&255);}
    if(!nodes[p.a].keep)emit(out,nodes[p.a].y);
    else{
        Bytes left;encode(left,p.a);int len=int(left.size());
        if(len<255-NY)emit(out,NY+len);
        else{emit(out,255);u16(out,len);}
        out.insert(out.end(),left.begin(),left.end());
    }
    encode(out,p.b);
}
static Bytes export_data(double lambda){
    fill(freq,freq+NQ,0);
    for(int i=1;i<28;i++){prune(roots[i],lambda);questions(roots[i]);}
    vector<int> order(NQ);iota(order.begin(),order.end(),0);
    stable_sort(order.begin(),order.end(),[](int a,int b){return freq[a]>freq[b];});
    fill(code,code+NQ,-1);
    for(int i=0;i<NC;i++) {question[i]=order[i];code[order[i]]=i+NY;}
    Bytes out;
    for(int u:units)u16(out,u);
    for(int q:question)u16(out,q);
    int start=int(out.size());out.resize(out.size()+27*2);
    for(int i=1;i<28;i++){
        int offset=int(out.size());
        int k=start+2*(i-1);
        out[k]=uint8_t(offset);out[k+1]=uint8_t(offset>>8);
        encode(out,roots[i]);
    }
    return out;
}
static Bytes fit_budget(int limit,double& lambda){
    Bytes out;
    double lo=0.,hi=4000.;
    for(int it=0;it<30;it++){
        double mid=(lo+hi)/2;
        Bytes t=export_data(mid);
        if(int(t.size())>limit)lo=mid;else{hi=mid;out=move(t);}
    }
    if(out.empty())throw runtime_error("budget");
    lambda=hi;
    return export_data(hi);
}
// Optional verification trace, produced directly from in-memory nodes.
// Do not read phoneme targets from the validation file.
static void reference(const string &path,const string &input){
    ifstream src(input);
    ofstream ref(path+".ref");
    if(!src || !ref)throw runtime_error("reference");
    string line, last;
    while(getline(src,line)){
        string w=line.substr(0,line.find_first_of("\t \r"));
        if(w.empty() || w==last)continue;
        last=w;
        int n=int(w.size());
        if(n>LTG2P_MAX_WORD)throw runtime_error(w);
        uint8_t g[LTG2P_MAX_WORD+2]{};
        Row r{};
        for(int i=1;i<=n;i++){
            int c=letter(w[i-1]);
            if(c<1 || c>27) throw runtime_error(w);
            g[i]=uint8_t(c);
        }
        ref<<w;
        int count=0;
        for(int i=1;i<=n;i++){
            ltg2p_features(g,n,i,r.x);
            int z=roots[g[i]];
            while(nodes[z].keep)z=test(nodes[z].q,r)?nodes[z].a:nodes[z].b;
            int u=units[nodes[z].y];
            ltg2p_update(r.x,u);
            while(u){
                ref<<' '<<((u&255)-1);
                count++;
                u>>=8;
            }
        }
        if(!count)ref<<' '<<int(LTG2P_AH);
        ref<<'\n';
    }
}
static void save(const string &path,int limit){
    if(limit<1024 || limit>65535)throw runtime_error("model budget");
    double hi;
    Bytes out=fit_budget(limit,hi);
    ofstream f(path);
    if(!f)throw runtime_error(path);
    f<<"/* Generated by train.cpp from CMUdict. */\n"
       "enum { LTG2P_LEAVES = "<<NY<<", LTG2P_WIDE = "<<NC+NY<<", LTG2P_ROOTS = "<<(NY+NC)*2<<" };\n"
       "static const uint8_t ltg2p_data[] = {\n";
    int k=0;
    for(int v:out) f<<(k%24==0?"  ":"")<<v<<','<<((++k%24)?"":"\n");
    f<<"\n};\n";
    cerr<<path<<" data "<<out.size()<<" lambda "<<hi<<"\n";
}
int main(int argc,char**argv){
    if(argc<5 || argc%2!=1){cerr<<"train aligned.tsv dev.tsv-or-dash budget out.inc [budget out.inc ...]\n";return 1;}
    ifstream f(argv[1]); if(!f)throw runtime_error(argv[1]);
    string w;
    map<int,int> hist;
    vector<pair<string,vector<int>>> data;
    while(f>>w){
        vector<int> ys(w.size());
        if(w.size()>L)throw runtime_error(w);
        for(int &u:ys){if(!(f>>u))throw runtime_error(w);hist[u]++;}
        data.emplace_back(w,move(ys));
    }
    vector<pair<int,int>> order;
    for(auto [u,n]:hist)order.emplace_back(-n,u);
    sort(order.begin(),order.end());
    map<int,int> labels;
    for(int i=0;i<NY;i++){units[i]=order.at(i).second;labels[units[i]]=i;}
    // Pass one observes reference history. Pass two includes two copies
    // of each history predicted by pass one and one reference history.
    // Targets in both passes are the same CMUdict alignment.
    constexpr int copies=2;
    for(int pass=0;pass<=1;pass++){
        if(pass){
            double lambda;
            fit_budget(12288,lambda);
            for(auto &r:rows)r.clear();
        }
        int skipped=0;
        for(auto &s:data){
            int n=int(s.first.size());uint8_t g[L+2]{};
            for(int i=1;i<=n;i++)g[i]=uint8_t(letter(s.first[i-1]));
            Row truth{},pred{};
            for(int i=1;i<=n;i++){
                int u=s.second[i-1],c=g[i];
                auto it=labels.find(u);
                ltg2p_features(g,n,i,truth.x);
                if(pass)ltg2p_features(g,n,i,pred.x);
                if(it!=labels.end()){
                    truth.y=pred.y=uint8_t(it->second);
                    rows[c].push_back(truth);
                    if(pass) for(int k=0;k<copies;k++)rows[c].push_back(pred);
                }else skipped++;
                ltg2p_update(truth.x,u);
                if(pass){
                    int z=roots[c];
                    while(nodes[z].keep) z=test(nodes[z].q,pred)?nodes[z].a:nodes[z].b;
                    ltg2p_update(pred.x,units[nodes[z].y]);
                }
            }
        }
        nodes.clear();
        h.clear();
        cerr<<"Rare labels omitted "<<skipped<<"\n";
        h.push_back(0.);
        for(int i=1;i<28;i++){
            auto &r=rows[i];
            while(h.size()<=r.size()){double n=double(h.size());h.push_back(n*log2(n));}
            roots[i]=grow(r.data(),r.data()+r.size(),0);
        }
        cerr<<"Unpruned nodes "<<nodes.size()<<"\n";
    }
    for(int i=3;i<argc;i+=2){
        save(argv[i+1],atoi(argv[i]));
        if(string(argv[2])!="-")reference(argv[i+1],argv[2]);
    }
}
