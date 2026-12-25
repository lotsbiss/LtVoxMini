/* Quantized context scores for Mandarin readings. Lexical entries,
   contextual rules and matched names take priority. */
typedef struct {
    uint16_t code,outputs,phone_start,num_keys;
    uint32_t key_start,weight_start;
} LtVClass;
typedef struct {uint16_t kind,x,y;} LtVFeature;
#include "pron_fit.inc"
#include "pron_domain.inc"
static uint16_t ltv_predict(const uint16_t *x,int i,int n,uint16_t base,uint16_t rule,unsigned flags){
    if(flags&16)return base;
    const uint16_t trusted=ltv_domain(x,i,n,base,flags);
    if(trusted)return trusted;
    if(rule)return rule;
    int left=0,right=(int)(sizeof(ltv_kinds)/sizeof(*ltv_kinds));
    while(left<right){
        int mid=left+(right-left)/2;
        if(ltv_kinds[mid].code<x[i])left=mid+1;else right=mid;
    }
    if(left>=(int)(sizeof(ltv_kinds)/sizeof(*ltv_kinds))||ltv_kinds[left].code!=x[i])return base;
    const LtVClass *r=ltv_kinds+left;
    const uint16_t *codes=ltv_codes+r->phone_start;
    int k=0;while(k<r->outputs && codes[k]!=base)k++;
    if(k==r->outputs)return base;
    int scores[10]={0};
    scores[k]=LTV_BASE;
    const uint16_t l=i?x[i-1]:0,u=i+1<n?x[i+1]:0,b=i>1?x[i-2]:0,a=i+2<n?x[i+2]:0;
    const uint16_t f[]={0,base,(uint16_t)(flags&1),l,u,b,a,i>2?x[i-3]:0,i+3<n?x[i+3]:0,b,u,l};
    const uint16_t g[]={0,0,0,0,0,0,0,0,0,l,a,u};
    const LtVFeature *tab=ltv_keys+r->key_start;
    int from=0;
    for(unsigned j=0;j<12;j++){
        left=from;right=r->num_keys;
        while(left<right){
            int mid=left+(right-left)/2;
            LtVFeature h=tab[mid];
            int less=h.kind<j||(h.kind==j&&(h.x<f[j]||(h.x==f[j]&&h.y<g[j])));
            if(less)left=mid+1;else right=mid;
        }
        if(left>=r->num_keys)break;
        from=left;
        if(tab[left].kind!=j || tab[left].x!=f[j] || tab[left].y!=g[j])continue;
        const int8_t *w=ltv_weight+r->weight_start+left*r->outputs;
        for(unsigned z=0;z<r->outputs;z++)scores[z]+=w[z];
    }
    int best=k;
    for(unsigned j=0;j<r->outputs;j++)if(scores[j]>scores[best])best=j;
    return scores[best]>scores[k]+LTV_GUARD+((flags&1)?LTV_LEX:0)?codes[best]:base;
}


