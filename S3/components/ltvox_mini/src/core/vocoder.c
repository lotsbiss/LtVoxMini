/* Integer-only streaming vocoder. Initial phases are stored as Q25.
   The targets use two's complement and arithmetic signed right shift. */
#include "tts.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define MINI_HOT IRAM_ATTR
#else
#define MINI_HOT
#endif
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
#define QROUND(x,n) (((x)+(INT64_C(1)<<((n)-1)))>>(n))

static inline int32_t sat(int64_t v){
    if(v>INT32_MAX)return INT32_MAX;
    if(v<INT32_MIN)return INT32_MIN;
    return (int32_t)v;
}
static inline int32_t mul30(int32_t x,int32_t y){
    // Only three bits in the low word influence the rounded quotient.
    uint32_t upper=(uint32_t)(((int64_t)x*y)>>32);
    uint32_t carry=(((uint32_t)x*(uint32_t)y>>29)+1u)>>1;
    return (int32_t)(upper*4u+carry);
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
#ifdef LTVOX_MINI_FLASH_LOOKUP
#include "lt_q31.inc"
#define FAST_ROTATION lt_q31
#else
#define FAST_ROTATION sin_full
#endif
#include "bin_pos.inc"
static inline int32_t sine(unsigned i){return sin_full[i&1023u];}
static inline uint32_t mag32(int32_t x){return x<0?0u-(uint32_t)x:(uint32_t)x;}

#define IFFT_N 256
static inline int32_t mulhi(int32_t a,int32_t b){
    return (int32_t)(((int64_t)a*b)>>32);
}
#ifndef LTVOX_MINI_S3_OPT
static __attribute__((noinline)) void ltvox_mini_ifft_run(int32_t *restrict r,int32_t *restrict im,unsigned half_bytes,
                         const int32_t *sn,unsigned step_bytes,unsigned count){
    int32_t *br=r+half_bytes/4,*bi=im+half_bytes/4;
    for(unsigned k=0;k<count;k++){
        // 0 and pi/2 use separate butterflies, so Q31 always fits.
#ifdef LTVOX_MINI_FLASH_LOOKUP
        int32_t x=br[k],y=bi[k],c=sn[1],s=sn[0];
#else
        int32_t x=br[k],y=bi[k],c=2*sn[256],s=2*sn[0];
#endif
        int32_t u=2*(mulhi(x,c)-mulhi(y,s));
        int32_t v=2*(mulhi(x,s)+mulhi(y,c)+1);
        br[k]=r[k]-u;bi[k]=im[k]-v;
        r[k]+=u;im[k]+=v;
        sn+=step_bytes/4;
    }
}
#else
void ltvox_mini_ifft_run(int32_t *r,int32_t *im,unsigned half_bytes,
                         const int32_t *sn,unsigned step_bytes,unsigned count);
#endif
static inline void combine(int32_t *r,int32_t *im,unsigned a,unsigned b,int32_t x,int32_t y){
    r[b]=r[a]-x; im[b]=im[a]-y;
    r[a]+=x; im[a]+=y;
}

static void ifft_stages(int32_t *r,int32_t *im){
    // Fuse stages 1 and 2. The only rotations are +1 and +i.
    for(unsigned a=0;a<IFFT_N;a+=4){
        combine(r,im,a,a+1,r[a+1],im[a+1]);
        combine(r,im,a+2,a+3,r[a+3],im[a+3]);
        combine(r,im,a,a+2,r[a+2],im[a+2]);
        combine(r,im,a+1,a+3,-im[a+3],r[a+3]);
    }
    for(unsigned len=8;len<=IFFT_N;len*=2){
        unsigned step=1024/len,hh=len/2,qq=len/4;
        for(unsigned base=0;base<IFFT_N;base+=len){
            unsigned mid=base+qq;
            combine(r,im,base,base+hh,r[base+hh],im[base+hh]);
            combine(r,im,mid,mid+hh,-im[mid+hh],r[mid+hh]);
            ltvox_mini_ifft_run(r+base+1,im+base+1,4*hh,FAST_ROTATION+step,4*step,qq-1);
            ltvox_mini_ifft_run(r+mid+1,im+mid+1,4*hh,FAST_ROTATION+256+step,4*step,qq-1);
        }
    }
}

/* Only sum the full spectrum when the conservative L1 bound from pack_noise
   could require guard bits. */
static __attribute__((optimize("O3"))) void fft(int32_t *restrict r,int32_t *restrict im,uint32_t bound){
    uint64_t sum=0;
    if(bound>(0x7f000000u>>10)){
        for(unsigned i=0;i<IFFT_N;i++)sum+=(uint64_t)mag32(r[i])+mag32(im[i]);
    }
    unsigned shift=0;
    while(sum>0x7f000000u){sum>>=1;shift++;}
    if(shift){
        for(unsigned j=0;j<IFFT_N;j++){r[j]>>=shift;im[j]>>=shift;}
    }
    ifft_stages(r,im);
    if(shift){
        int32_t mult=1<<shift;
        for(unsigned j=0;j<IFFT_N;j++){
            r[j]=sat((int64_t)r[j]*mult);im[j]=sat((int64_t)im[j]*mult);
        }
    }
}
#include "noise.inc"
#include "fast_noise.inc"
#include "phase_unpack.inc"
// Round Q22 log amplitudes to signed Q9. The Q15 phase matrix has
// max row L1 97438. Its product fits 32 bits (97438*17204 including midpoint residual), and
// the resulting Q25 phase error is bounded by 0.00291 radians.
// Unsigned doubling followed by a sign test saturates exactly at both ends.
static inline int32_t twice_sat(int32_t x){
    int32_t r=(int32_t)((uint32_t)x*2u);
    return (r^x)<0?(INT32_MAX^(x>>31)):r;
}
// 0 <= delta < 600 * 65536. Split the quotient to avoid a 40-bit
// numerator. floor((delta << 14)/600) == floor(delta * 2048 / 75).
static inline int32_t taper_q30(uint32_t delta){
    uint32_t q=delta/75u,r=delta-q*75u;
    return (int32_t)((q<<11)+((r<<11)/75u));
}
#ifdef LTVOX_MINI_S3_OPT
// No call or stack round trip per harmonic. All 40 Q9 inputs stay in
// q0..q4 for both 40-term dot products. ACCX fits int32 by the L1 bound.
static inline __attribute__((always_inline)) void ltvox_mini_phase9_pair(
        int32_t sums[2],const int16_t *x,const int16_t *w){
#define LT_PHASE_DOT(dst) \
        "ee.zero.accx\n" \
        "ee.vld.128.ip q5, %[w], 16\n" \
        "ee.vmulas.s16.accx.ld.ip q6, %[w], 16, q0, q5\n" \
        "ee.vmulas.s16.accx.ld.ip q5, %[w], 16, q1, q6\n" \
        "ee.vmulas.s16.accx.ld.ip q6, %[w], 16, q2, q5\n" \
        "ee.vmulas.s16.accx.ld.ip q5, %[w], 16, q3, q6\n" \
        "ee.vmulas.s16.accx q4, q5\n" \
        "rur.accx_0 " dst "\n"
    __asm__ volatile(
        "ee.vld.128.ip q0, %[x], 16\n"
        "ee.vld.128.ip q1, %[x], 16\n"
        "ee.vld.128.ip q2, %[x], 16\n"
        "ee.vld.128.ip q3, %[x], 16\n"
        "ee.vld.128.ip q4, %[x], 16\n"
        LT_PHASE_DOT("%[a]")
        LT_PHASE_DOT("%[b]")
        : [x]"+&a"(x),[w]"+&a"(w),[a]"=&a"(sums[0]),[b]"=&a"(sums[1])
        : : "memory");
#undef LT_PHASE_DOT
}
#endif
static inline int32_t phase_at(const int16_t *x,uint32_t pos){
    unsigned k=pos>>20;
    if(k>510)k=510,pos=511u<<20;
    int32_t sums[2];
#ifdef LTVOX_MINI_S3_OPT
    ltvox_mini_phase9_pair(sums,x,phase_map[k]);
#else
    for(unsigned j=0;j<2;j++){
        int32_t sum=0;
        for(unsigned i=0;i<40;i++)sum+=(int32_t)x[i]*phase_map[k+j][i];
        sums[j]=sum;
    }
#endif
    int32_t a=twice_sat(sums[0]),b=twice_sat(sums[1]);
    return (int32_t)(a+QROUND(((int64_t)b-a)*(pos&0xfffffu),20));
}
static const uint16_t fast_pos[501]={
0,465,914,1349,1771,2180,2578,2964,3340,3706,4062,4410,4748,5079,5402,5718,
6026,6328,6623,6912,7195,7473,7745,8011,8273,8530,8782,9029,9273,9512,9746,9977,
10205,10428,10648,10864,11077,11287,11494,11698,11898,12096,12291,12483,12673,12860,13045,13227,
13406,13584,13759,13932,14103,14271,14438,14603,14766,14926,15085,15243,15398,15552,15704,15854,
16003,16150,16295,16439,16582,16723,16863,17001,17138,17273,17408,17540,17672,17803,17932,18060,
18186,18312,18437,18560,18682,18804,18924,19043,19161,19278,19394,19509,19624,19737,19849,19961,
20071,20181,20290,20397,20505,20611,20716,20821,20925,21028,21130,21232,21333,21433,21532,21631,
21729,21826,21923,22018,22114,22208,22302,22396,22488,22580,22672,22763,22853,22943,23032,23120,
23208,23295,23382,23469,23554,23640,23724,23809,23892,23975,24058,24140,24222,24303,24384,24464,
24544,24623,24702,24781,24859,24936,25013,25090,25166,25242,25318,25393,25467,25541,25615,25689,
25762,25834,25907,25978,26050,26121,26192,26262,26332,26402,26471,26540,26609,26677,26745,26813,
26880,26947,27014,27080,27147,27212,27278,27343,27408,27472,27536,27600,27664,27727,27790,27853,
27915,27977,28039,28101,28162,28223,28284,28345,28405,28465,28525,28584,28643,28702,28761,28819,
28878,28936,28993,29051,29108,29165,29222,29278,29335,29391,29447,29502,29558,29613,29668,29723,
29777,29832,29886,29940,29993,30047,30100,30153,30206,30259,30311,30363,30415,30467,30519,30570,
30622,30673,30724,30774,30825,30875,30925,30975,31025,31075,31124,31174,31223,31272,31320,31369,
31417,31466,31514,31561,31609,31657,31704,31751,31799,31845,31892,31939,31985,32032,32078,32124,
32169,32215,32261,32306,32351,32396,32441,32486,32531,32575,32620,32664,32708,32752,32796,32839,
32883,32926,32969,33012,33055,33098,33141,33184,33226,33268,33310,33353,33394,33436,33478,33519,
33561,33602,33643,33684,33725,33766,33807,33847,33888,33928,33968,34008,34048,34088,34128,34168,
34207,34247,34286,34325,34364,34403,34442,34481,34519,34558,34596,34635,34673,34711,34749,34787,
34825,34862,34900,34937,34975,35012,35049,35086,35123,35160,35197,35234,35270,35307,35343,35379,
35415,35452,35488,35524,35559,35595,35631,35666,35702,35737,35772,35808,35843,35878,35913,35947,
35982,36017,36051,36086,36120,36154,36189,36223,36257,36291,36325,36359,36392,36426,36459,36493,
36526,36560,36593,36626,36659,36692,36725,36758,36791,36823,36856,36888,36921,36953,36985,37018,
37050,37082,37114,37146,37178,37209,37241,37273,37304,37336,37367,37399,37430,37461,37492,37523,
37554,37585,37616,37647,37677,37708,37739,37769,37800,37830,37860,37891,37921,37951,37981,38011,
38041,38071,38100,38130,38160,38189,38219,38248,38278,38307,38336,38366,38395,38424,38453,38482,
38511,38540,38568,38597,38626,38654,38683,38711,38740,38768,38796,38825,38853,38881,38909,38937,
38965,38993,39021,39049,39076,39104,39132,39159,39187,39214,39242,39269,39296,39324,39351,39378,
39405,39432,39459,39486,39513,39540,39567,39593,39620,39647,39673,39700,39726,39753,39779,39805,
39831,39858,39884,39910,39936
};
// Linear interpolation on a 24 Hz mel grid. The position is in Q10.
static inline int32_t fast_mag(uint32_t hz,const int32_t *bands){
    unsigned i=(hz>>16)/24u,rest=hz-i*24u*HZ_SCALE;
    unsigned p=1024*fast_pos[i]+((fast_pos[i+1]-fast_pos[i])*rest+768)/1536;
    unsigned k=p>>20;
    int32_t a=bands[39];
    if(k<39)a=bands[k]+mulhi(bands[k+1]-bands[k],(p&0xfffffu)<<11)*2;
    return a;
}
static inline int32_t exp_fast(int32_t a){
    int32_t lg=mulhi(a,LOG2E_Q30);
    int sh=5-(lg>>20);
    return sh>30?0:exp2_q30[((uint32_t)lg>>13)&127u]>>sh;
}
static void harmonics(int32_t *r,int32_t *im,const int32_t *bands,
                      uint64_t step,int32_t voiced,const uint8_t *theta,const int32_t *residual,unsigned frame,const LtSpeaker *speaker){
    memset(r,0,81*sizeof(*r));memset(im,0,81*sizeof(*im));
    _Alignas(16) int16_t phase_input[40];
    for(int i=0;i<40;i++)phase_input[i]=(int16_t)((bands[i]+4096)>>13);
    uint64_t turns=0,inc=step*24000u,ramp=UINT64_C(1)<<31;
    for(unsigned k=1;k<=80;k++){
        turns+=step; ramp+=inc;
        if(turns>=(UINT64_C(1)<<47))break;
        uint32_t hz=(uint32_t)(ramp>>32);
        if(hz>=11400u*HZ_SCALE)break;
        int32_t voice=voiced;
        if(hz>10800u*HZ_SCALE){
            unsigned delta=11400u*HZ_SCALE-hz;
            voice=mul30(voice,taper_q30(delta));
        }
        int32_t logamp=fast_mag(hz,bands);
        if(k<=16)logamp=sat((int64_t)logamp+QROUND((int64_t)residual[24+k-1],4));
        if(logamp>2097152)logamp=2097152;
        int32_t amp=mul30(exp_fast(logamp),voice);
        int32_t mag=twice_sat(amp);
        if(!mag)continue;
        int32_t ph=phase_at(phase_input,(uint32_t)(turns>>18));
#ifdef LTVOX_MINI_S3_OPT
        // s64_init validates 4-byte model alignment, theta is at +64.
        typedef int32_t alias32 __attribute__((may_alias));
        int32_t th=((const alias32 *)(const void *)theta)[k-1];
#else
        int32_t th;memcpy(&th,theta+4*(k-1),4);
#endif
        /* Radians predicted for this frame, before the packed inverse FFT. */
        int64_t phi=(int64_t)ph+th+(speaker?speaker->phase[k-1]*8192:0)+phase_scatter(residual+40,hz,k,frame);
        if(k<=24)phi+=QROUND((int64_t)residual[k-1],1);
        // Fuse the two existing roundings. Only bits 47..56 select the
        // sine entries; unsigned wrap also covers negative phase values.
        uint64_t rounded=(uint64_t)phi*683565276u+(UINT64_C(1)<<24)+(UINT64_C(1)<<46);
        unsigned p=(unsigned)(rounded>>47);
        r[k]=mul30(mag,sine(p));
        im[k]=-mul30(mag,sine(p+256));
    }
}

#include "fast_mix.inc"

static int MINI_HOT render_tick(S64Tts *t,const int32_t *h,S64Write emit,void *arg){
    S64Dsp *d=&t->work.net.dsp;
    // f0 = 200 * exp(log_pitch / 2). One semitone adds 2 ln(2) / 12
    // in Q27. Change only the oscillator, after midpoint reconstruction.
    int32_t pitch=h[0];
    if(t->render_pitch)pitch=sat((int64_t)pitch+t->render_pitch*15505440);
    uint64_t step=step_q48(pitch);
    if(!step||step>=(UINT64_C(1)<<47))return S64_ENET;
    int32_t voicing=sigmoid_q30(h[1]);
    int32_t *r=d->bank[d->frame&1u].y[0],*im=d->bank[d->frame&1u].y[1];
    int32_t *hr=d->hop.noise,*hi=hr+81;
    harmonics(hr,hi,h+2,step,voicing,t->voice.model+64,h+66,d->frame,t->speaker);
    uint32_t bound=pack_noise(r,im,d->frame,h+42,hr,hi);
    fft(r,im,bound);
    r[256]=r[0]; // Guard sample for branch-free wavetable interpolation.
    int rc=synth_tick(d,step,emit,arg);
    if(!rc)d->frame++;
    return rc;
}

/* The half-rate network keeps its original timing. Reconstruct each
   missing 256-sample block in acoustic space, before the source model. */
#ifdef LTVOX_MINI_MIDPOINT
#include "mid_weights.inc"
#include "midlayer.inc"
#endif
int s64_render_span(S64Tts *t,S64Write emit,void *arg,unsigned hops){
    S64Dsp *d=&t->work.net.dsp;
    const int32_t *h=t->work.net.h;
    if((!hops)!=(d->frame==0))return S64_ENET;
    if(hops==2){
        for(unsigned j=0;j<112;j++){
            int32_t a=d->prior[j],b=h[j];
            // a + (b-a)/2, rounded towards a, without signed overflow.
            d->midpoint[j]=(a&b)+((a^b)>>1)+((a>b)&(a^b));
        }
#ifdef LTVOX_MINI_MIDPOINT
        lt_mid_apply(d->midpoint,d->prior,h,t->speaker_index);
#endif
        int e=render_tick(t,d->midpoint,emit,arg);if(e)return e;
    }else if(hops>2){
        // Only the initial forced endpoint can have a three-hop gap.
        for(unsigned q=1;q<hops;q++){
            for(unsigned j=0;j<112;j++){
                int32_t a=d->prior[j];
                d->midpoint[j]=(int32_t)(a+(((int64_t)h[j]-a)*q)/(int32_t)hops);
            }
            int e=render_tick(t,d->midpoint,emit,arg);if(e)return e;
        }
    }
    memcpy(d->prior,h,sizeof(d->prior));
    return render_tick(t,h,emit,arg);
}
