#include "corpus.h"
// Letter-to-0/1/2-phone alignment. Passes 1..5 learn the marginal
// emissions, then use the neighboring letters with Bayesian smoothing.
static constexpr int NG=28;
static constexpr int NC=NG+2*NG*NG;
struct Counts {double mass, hist[K];};
static Counts tables[2][NC];
static double prob(const Counts *tab,int l,int c,int r,int u,int iter){
    const double prior=(u==0?0.15:(u<40?0.84/39:0.01/(39*39)));
    const double p=(tab[c].hist[u]+0.2*prior)/(tab[c].mass+0.2);
    if(iter<5) return p;
    const auto &a=tab[NG+c*NG+l], &b=tab[NG+NG*NG+c*NG+r];
    const double pl=(a.hist[u]+12*p)/(a.mass+12), pr=(b.hist[u]+12*p)/(b.mass+12);
    return sqrt(pl*pr);
}
static void update(Counts *t,int l,int c,int r,int u,double v){
    for(int i:{c,NG+c*NG+l,NG+NG*NG+c*NG+r}){t[i].hist[u]+=v;t[i].mass+=v;}
}
static double fit(Sample &s,const Counts *tab,Counts *next,int iter,bool best){
    const int n=int(s.word.size()), m=int(s.p.size());
    double f[L+1][L+1]{},b[L+1][L+1]{},w[L][L+1][3];
    int choice[L+1][L+1];
    f[0][0]=1;
    int emit[L+1][3]{};
    for(int j=0;j<m;j++){
        emit[j][1]=(s.p[j]&63)+1;
        if(j+1<m)emit[j][2]=emit[j][1]+40*((s.p[j+1]&63)+1);
    }
    for(int i=0;i<n;i++){
        int l=s.g[i], c=s.g[i+1], r=s.g[i+2];
        for(int j=max(0,m-2*(n-i));j<=min(m,2*i);j++){
            for(int k=max(0,m-j-2*(n-i-1));k<=min(2,m-j);k++){
                double a=prob(tab,l,c,r,emit[j][k],iter);
                if(k==0){if(c==l) a*=4; if(c==27) a*=8;}
                w[i][j][k]=a;
                double v=f[i][j]*a;
                if(!best) f[i+1][j+k]+=v;
                else if(v>f[i+1][j+k]){ f[i+1][j+k]=v; choice[i+1][j+k]=k; }
            }
        }
    }
    assert(f[n][m]>0);
    if(best){
        s.units.resize(n);
        for(int i=n,j=m;i>0;i--){
            int k=choice[i][j]; j-=k;
            s.units[i-1]=k==0?0:(s.p[j]+1)+(k==2?256*(1+s.p[j+1]):0);
        }
    }else{
        b[n][m]=1/f[n][m];
        for(int i=n-1;i>=0;i--){
            int l=s.g[i], c=s.g[i+1], r=s.g[i+2];
            for(int j=max(0,m-2*(n-i));j<=min(m,2*i);j++){
                for(int k=max(0,m-j-2*(n-i-1));k<=min(2,m-j);k++){
                    double v=w[i][j][k]*b[i+1][j+k];
                    b[i][j]+=v;
                    update(next,l,c,r,emit[j][k],f[i][j]*v);
                }
            }
        }
    }
    return log(f[n][m]);
}
int main(int argc,char**argv){
    if(argc<3){cerr<<"align train.tsv aligned.tsv\n";return 1;}
    vector<Sample> data=read_train(argv[1]);cerr<<"Training words "<<data.size()<<'\n';
    map<int,int> hist[NG];
    for(int iter=0;iter<=10;iter++){
        double ll=0;
        auto tab=tables[iter%2], next=tables[1-iter%2];
        fill(next,next+NC,Counts{});
        for(auto &s:data) ll+=fit(s,tab,next,iter,iter==10);
        cerr<<"iter "<<iter<<" log p "<<ll/data.size()<<'\n';
    }
    ofstream out(argv[2]);
    if(!out)throw runtime_error(argv[2]);
    for(auto &s:data){
        out<<s.word;
        for(int i=0;i<int(s.units.size());i++){
            int u=s.units[i];hist[s.g[i+1]][u]++;out<<'\t'<<u;
        }
        out<<'\n';
    }
    for(int c=1;c<NG;c++){
        cout<<unletter(c)<<' '<<hist[c].size();
        vector<pair<int,int>> v;
        for(auto [u,n]:hist[c]) v.emplace_back(-n,u);
        sort(v.begin(),v.end());
        for(auto [neg,u]:v){
            if(-neg<50) break;
            cout<<' '<<(u?display((u&255)-1):"_")<<(u>=256?"+"+display((u>>8)-1):"")<<'='<<-neg;
        }
        cout<<'\n';
    }
}
