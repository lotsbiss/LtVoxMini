/* Integer-only streaming vocoder. Initial phases are stored as Q25.
   The targets use two's complement and arithmetic signed right shift. */
#include "tts.h"
#include <string.h>
#include <limits.h>
#if (-2 >> 1) != -1
#error This renderer requires arithmetic right shift
#endif
#include "fixed_tables.inc"
#define ONE30 INT32_C(1073741824)
#define LOG2E_Q30 INT32_C(1549082005)
#define LN2_Q30 INT32_C(744261118)
#define HZ_SCALE 65536u
#define AUDIO_F 27
#define QROUND(x,n) (((x)+(INT64_C(1)<<((n)-1)))>>(n))

static inline int32_t sat(int64_t v){
    if(v>INT32_MAX)return INT32_MAX;
    if(v<INT32_MIN)return INT32_MIN;
    return (int32_t)v;
}
static inline int32_t mul30(int32_t x,int32_t y){
    return (int32_t)QROUND((int64_t)x*y,30);
}
static inline unsigned zeros(uint32_t x){
#if defined(__GNUC__) || defined(__clang__)
    return (unsigned)__builtin_clz(x);
#else
    unsigned n=0;
    if(x<65536){n+=16;x<<=16;} if(x<16777216u){n+=8;x<<=8;}
    if(x<268435456u){n+=4;x<<=4;}if(x<1073741824u){n+=2;x<<=2;}
    return n+(x>>31==0);
#endif
}
/* log2(x), Q25. A small LUT plus a second-order correction for the
   curvature of log2 on each of the 256 normalized intervals. x > 0. */
static int32_t lg2(uint32_t x){
    unsigned z=zeros(x);
    uint32_t m=x<<z;
    unsigned i=(m>>23)&255;
    int32_t f=(int32_t)((m>>7)&65535u);
    int32_t d=log2_q25[i+1]-log2_q25[i];
    int32_t dd=d-(log2_q25[i+2]-log2_q25[i+1]);
    int32_t bowed=(int32_t)(((uint32_t)f*(65536u-f))>>16);
    int32_t corr=(dd*bowed+65536)>>17;
    return (int32_t)((31u-z)<<25)+log2_q25[i]+(int32_t)QROUND((int64_t)f*d,16)+corr;
}
/* Q30 2^fraction. 128 intervals, third-order residual. */
static int32_t power_mant(uint32_t f){
    int32_t m=exp2_q30[(f>>23)&127u];
    int32_t r=mul30((int32_t)(f&0x7fffffu),LN2_Q30);
    int32_t sq=mul30(r,r);
    int32_t dr=r+((sq+1)>>1)+(mul30(sq,r)+3)/6;
    return sat((int64_t)m+mul30(m,dr));
}
/* Neural timing uses the same exponent and log tables as the renderer. */
int s64_duration(int32_t ld,uint32_t speed_q16){
    if(ld<=0)return 1;
    if(ld>8*67108864)return -1;
    int64_t y=QROUND((int64_t)ld*LOG2E_Q30,26);
    uint64_t a=((uint64_t)power_mant((uint32_t)y)<<(unsigned)(y>>30))-ONE30;
    uint64_t b=(uint64_t)speed_q16<<14;
    int d=(int)(a/b);
    uint64_t twice=(a-(uint64_t)d*b)*2;
    d+=twice>b || (twice==b && (d&1));
    return d?d:1;
}
int32_t s64_log_duration(unsigned d){
    return (int32_t)(((int64_t)lg2(d)*LN2_Q30+3*(1<<28))/(3*(1<<29)));
}
/* exp(logQ22), output F fractional bits. Range capped at exp(4) for bands. */
static int32_t exp_q(int32_t x,int frac){
    if(x>4*4194304)x=4*4194304;
    int64_t y=QROUND((int64_t)x*LOG2E_Q30,22);
    int shift=30-frac-(int)(y>>30);
    if(shift>31)return 0;
    int32_t m=power_mant((uint32_t)y);
    return shift>0?(int32_t)QROUND((int64_t)m,shift):m;
}
/* Q48 turns/sample. High precision here prevents pitch quantization from
   producing a growing phase difference during long utterances. */
static uint64_t step_q48(int32_t logpitch_q27){
    int64_t y=QROUND((int64_t)logpitch_q27*LOG2E_Q30,28);
    int shift=18+(int)(y>>30);
    if(shift<0||shift>23)return 0;
    uint64_t num=(uint64_t)power_mant((uint32_t)y)<<shift;
    return (num+60u)/120u; /* f0 = 200 * exp(logpitch / 2), rate 24000 */
}
static int32_t sigmoid_q30(int32_t x){
    int32_t u=exp_q(x>0?-x:x,30);
    int32_t y=(int32_t)((UINT64_C(1)<<60)/((uint32_t)ONE30+u));
    return x<0?ONE30-y:y;
}
#include "twiddle.inc"
#include "bin_pos.inc"
static inline int32_t sine(unsigned i){return sin_full[i&1023u];}
static int32_t osc_sin(uint32_t phase){
    unsigned k=phase>>22;
    int32_t a=sine(k);
    return a+(int32_t)QROUND((int64_t)(sine(k+1)-a)*(phase&0x3fffffu),22);
}
static int32_t interp(const int32_t *b,unsigned n,uint32_t pos){
    unsigned j=pos>>20;
    if(j>=n-1)return b[n-1];
    return (int32_t)(b[j]+QROUND(((int64_t)b[j+1]-b[j])*(pos&0xfffffu),20));
}
static int32_t mel(const int32_t *b,unsigned n,uint32_t hz_q16){
    int32_t l=lg2(hz_q16+700u*HZ_SCALE)-854000933; /* subtract log2(700*2^16) */
    if(l<=0)return b[0];
    int32_t scale=n==40?625936208:369141866;
    return interp(b,n,(uint32_t)QROUND((int64_t)l*scale,31));
}
static inline uint32_t mag32(int32_t x){return x<0?0u-(uint32_t)x:(uint32_t)x;}

/* The same 512 complex slots serve the inverse transforms. A conservative
   input L1 bound reserves guard bits only when needed. All butterfly
   products are signed 32x32 -> 64 with Q30 twiddles. */
static inline int32_t mulhi(int32_t a,int32_t b){
    return (int32_t)(((int64_t)a*b)>>32);
}
static inline void combine(int32_t *r,int32_t *im,unsigned a,unsigned b,int32_t x,int32_t y){
    r[b]=r[a]-x; im[b]=im[a]-y;
    r[a]+=x; im[a]+=y;
}

static __attribute__((noipa,section(".iram1.mini_fft"))) void ifft_stages(int32_t *r,int32_t *im){
    // Fuse stages 1 and 2. The only rotations are +1 and +i.
    for(unsigned a=0;a<512;a+=4){
        combine(r,im,a,a+1,r[a+1],im[a+1]);
        combine(r,im,a+2,a+3,r[a+3],im[a+3]);
        combine(r,im,a,a+2,r[a+2],im[a+2]);
        combine(r,im,a+1,a+3,-im[a+3],r[a+3]);
    }
    for(unsigned len=8;len<=512;len*=2){
        unsigned step=1024/len,hh=len/2,qq=len/4;
        for(unsigned base=0;base<512;base+=len){
            unsigned mid=base+qq;
            combine(r,im,base,base+hh,r[base+hh],im[base+hh]);
            combine(r,im,mid,mid+hh,-im[mid+hh],r[mid+hh]);
            for(unsigned j=1;j<qq;j++){
                int32_t c=sine(256+j*step),sn=sine(j*step);
                unsigned lo=base+j,hi=lo+hh;
                int32_t x=r[hi],y=im[hi];
                // Rotate both quadrants using RV32 MULH. The +/-1, +/-i
                // cases are handled above, so both Q31 twiddles fit.
                c*=2;sn*=2;
                combine(r,im,lo,hi,2*(mulhi(x,c)-mulhi(y,sn)),
                        2*(mulhi(x,sn)+mulhi(y,c)+1));
                lo+=qq;hi+=qq;
                x=r[hi];y=im[hi];
                combine(r,im,lo,hi,2*(mulhi(x,-sn)-mulhi(y,c)),
                        2*(mulhi(x,c)+mulhi(y,-sn)+1));
            }
        }
    }
}
/* Spectrum packing already accumulated a bound. Sum all magnitudes only
   when the bound is near overflow. */
static __attribute__((optimize("O3"))) void fft(int32_t *restrict r,int32_t *restrict im,uint32_t bound){
    uint64_t sum=0;
    if(bound>(0x7f000000u>>10)){
        for(unsigned i=0;i<512;i++)sum+=(uint64_t)mag32(r[i])+mag32(im[i]);
    }
    unsigned shift=0;
    while(sum>0x7f000000u){sum>>=1;shift++;}
    if(shift){
        for(unsigned j=0;j<512;j++){r[j]>>=shift;im[j]>>=shift;}
    }
    ifft_stages(r,im);
    if(shift){
        int32_t mult=1<<shift;
        for(unsigned j=0;j<512;j++){
            r[j]=sat((int64_t)r[j]*mult);im[j]=sat((int64_t)im[j]*mult);
        }
    }
}
#include "noise.inc"
#include "fast_noise.inc"
#ifdef LT_MINI_DIRECT_PHASE
#include "phase_map.inc"
int s64_phase_init(void){return 1;}
#else
#include "phase_unpack.inc"
#endif
#ifdef LT_MINI_FAST
void mini_phase40(int64_t *dst,const int32_t *b,const int16_t *u);
#endif
/* Q22 log bands -> Q25 minimum phase. Interpolate only the two
   frequency rows needed by this harmonic. No FFT scratch is needed. */
static __attribute__((noinline,optimize("O3"))) int32_t phase_at(const int32_t *b,uint32_t pos){
    unsigned k=pos>>20;
    if(k>510)k=510,pos=511u<<20;
#ifdef LT_MINI_FAST
    int64_t sums[2];
    mini_phase40(sums,b,phase_map[k]);
    int64_t a=sums[0],z=sums[1];
#else
    const int16_t *u=phase_map[k],*v=phase_map[k+1];
    int64_t a=0,z=0;
    for(unsigned i=0;i<40;i++){
        a+=(int64_t)b[i]*u[i];
        z+=(int64_t)b[i]*v[i];
    }
#endif
    int32_t x=sat(QROUND(a,PH_SHIFT)),y=sat(QROUND(z,PH_SHIFT));
    return sat((int64_t)x+QROUND(((int64_t)y-x)*(pos&0xfffffu),20));
}
static void harmonics(int32_t *r,int32_t *im,const int32_t *bands,
                      uint64_t step,int32_t voiced,const uint8_t *theta,const int32_t *residual,unsigned frame,const LtSpeaker *speaker){
    memset(r,0,81*sizeof(*r));memset(im,0,81*sizeof(*im));
    for(unsigned k=1;k<=80;k++){
        uint64_t turns=step*k;
        if(turns>=(UINT64_C(1)<<47))break;
        uint32_t hz=(uint32_t)((turns*24000u+UINT64_C(2147483648))>>32);
        if(hz>=11400u*HZ_SCALE)break;
        int32_t voice=voiced;
        if(hz>10800u*HZ_SCALE){
            unsigned delta=11400u*HZ_SCALE-hz;
            voice=mul30(voice,(int32_t)(((uint64_t)delta<<14)/600u));
        }
        int32_t logamp=mel(bands,40,hz);
        if(k<=16)logamp=sat((int64_t)logamp+QROUND((int64_t)residual[24+k-1],4));
        if(logamp>2097152)logamp=2097152;
        int32_t amp=mul30(exp_q(logamp,25),voice);
#if PULSE
        int32_t ds=pulse_scatter(residual+50,hz,k,frame);
        amp=mul30(amp,ONE30+ds);
#endif
        int32_t mag=sat((int64_t)amp*2);
        int32_t ph=phase_at(bands,(uint32_t)(turns>>18));
        int32_t th;memcpy(&th,theta+4*(k-1),4);
        /* Radians predicted for this frame, before the packed inverse FFT. */
        int64_t phi=(int64_t)ph+th+(speaker?speaker->phase[k-1]*8192:0)+phase_scatter(residual+40,hz,k,frame);
        if(k<=24)phi+=QROUND((int64_t)residual[k-1],1);
        uint32_t p=(uint32_t)QROUND(phi*683565276,25);
        r[k]=mul30(mag,osc_sin(p));
        im[k]=-mul30(mag,osc_sin(p+0x40000000u));
    }
}
#include "fast_mix.inc"
int s64_render_span(S64Tts *t,S64Write emit,void *arg,unsigned hops){
    S64Dsp *d=&t->work.net.dsp;
    const int32_t *h=t->work.net.h;
    uint64_t step=step_q48(h[0]);
    if(!step||step>=(UINT64_C(1)<<47))return S64_ENET;
    int32_t voicing=sigmoid_q30(h[1]);
    int32_t *r=d->bank[d->frame&1u][0],*im=d->bank[d->frame&1u][1];
    int32_t *hr=d->hop.harmonics,*hi=hr+81;
    harmonics(hr,hi,h+2,step,voicing,t->voice.model+64,h+66,d->frame,t->speaker);
    uint32_t bound=pack_noise(r,im,d->frame,h+42,hr,hi);
    fft(r,im,bound);
    int rc=synth_hops(d,step,hops,emit,arg);
    if(!rc)d->frame++;
    return rc;
}
