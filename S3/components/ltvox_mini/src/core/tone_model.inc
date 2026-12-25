/* Optional learned Mandarin pitch branch for the 01/03 CN adapters.
 * Input is a context of tone labels, relative phone phase and log duration.
 * The five-tap receptive field is inside the model, BEFORE F0 conditioning,
 * spectral prediction, source generation, and rendering. All Q12 weights.
 */
#include "tone_labels.inc"
typedef struct {unsigned t,l,r; int32_t duration;} ToneInput;
static inline unsigned tone_label(const S64Tts *t,int i){
    if(i<0 || (unsigned)i>=t->count)return 6;
    unsigned id=t->ids[i]&511u;
    return id<505?lt_tone_label[id]:6;
}
static ToneInput tone_input(const S64Tts *t,int i,int32_t logd){
    ToneInput z={0,0,0,0};
    unsigned q=tone_label(t,i);
    int onset=q==0;
    int mid=i+onset;
    if(onset)q=tone_label(t,mid);
    if(q<1||q>5)return z;
    unsigned l=tone_label(t,mid-1);
    if(!l)l=tone_label(t,mid-2);
    unsigned r=tone_label(t,mid+1);
    if(!r)r=tone_label(t,mid+2);
    z.t=q+5*onset;
    z.l=11+(z.t-1)*7+l;
    z.r=81+(z.t-1)*7+r;
    z.duration=logd-(onset?ONE26/2:(ONE26*4/5));
    return z;
}
static inline int32_t tone_knot(const LtSpeaker *v,ToneInput z,int k){
    const int16_t (*w)[7]=v->tone;
    int32_t x=(int32_t)w[z.t][k]+w[z.l][k]+w[z.r][k];
    return clamp32((int64_t)x*16384+ROUND_SHIFT((int64_t)w[150+z.t][k]*z.duration,12));
}
static inline int32_t tone_at(const LtSpeaker *v,ToneInput z,int32_t a){
    if(!z.t)return 0;
    int k=(a*6)>>26;
    if(k>5)k=5;
    int32_t b=tone_knot(v,z,k),d=tone_knot(v,z,k+1);
    int64_t r=b+ROUND_SHIFT(((int64_t)d-b)*(a*6-k*ONE26),26);
    const int32_t lim=ONE26/2;
    return r>lim?lim:r< -lim?-lim:(int32_t)r;
}
static inline int32_t tone_context(const S64Stream *s,unsigned center){
    const int32_t *x=s->tone_ring;
    return (int32_t)ROUND_SHIFT((int64_t)x[(center+8)%10]+4LL*x[(center+9)%10]+
      6LL*x[center%10]+4LL*x[(center+1)%10]+x[(center+2)%10],4);
}

