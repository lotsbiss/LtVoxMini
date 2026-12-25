/* Portable white-box checks for the ESP32-S3 FAST renderer.
   Compile from the project root, as documented in PROFILE.md. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#define S64_WIDTH 24
#define LT_CN51
#define LT_CONTEXT_FOLLOWUP
#define LTVOX_MINI_MIDPOINT 1
#include "../../components/ltvox_mini/src/core/vocoder.c"

#define REQUIRE(cond) do { if(!(cond)){fprintf(stderr,"FAILED line %d\n",__LINE__);exit(2);} } while(0)
_Static_assert(sizeof(((S64Dsp *)0)->bank)<=4160,"unexpected double buffer size");
static uint32_t state=0xc97ba61fu;
static uint32_t random_word(void){
    state=state*1664525u+1013904223u;
    return state;
}
static unsigned reverse8(unsigned i){
    unsigned x=0;
    for(int k=0;k<8;k++,i>>=1)x=2*x+(i&1);
    return x;
}
// Independent reference in two stages: generate noise in ordinary bin order, then combine
// with the harmonics and bit-reverse each destination independently.
static void reference(int32_t *r,int32_t *im,uint32_t frame,const int32_t *b,const int32_t *hr,const int32_t *hi){
    uint32_t z=0xc169155du+frame*0x9e3779b9u;
    if(!z)z=1;
    int32_t nr[129],ni[129];
    for(int j=0;j<=128;j++){
        unsigned p=noise_pos[2*j],i=p>>20;
        int32_t a=i<23?b[i]+(int32_t)((((int64_t)b[i+1]-b[i])*(p&1048575u))>>20):b[23];
        if(a>4*4194304)a=4*4194304;
        if(a< -20*4194304)a= -20*4194304;
        int32_t lg=(int32_t)(((int64_t)a*LOG2E_Q30)>>32);
        int sh=5-(lg>>20);
        int32_t env=exp2_q30[((uint32_t)lg>>13)&127u]>>(sh>30?30:sh<0?0:sh);
        z^=z<<13;z^=z>>17;z^=z<<5;
        nr[j]=(int32_t)(((int64_t)env*gnoise[z&255]*5793)>>32);
        ni[j]=(int32_t)(((int64_t)env*gnoise[z>>24]*5793)>>32);
    }
    ni[0]=ni[128]=0;
    for(unsigned j=0;j<256;j++){
        unsigned k=j<=128?j:256-j, slot=reverse8(j);
        int32_t x=k&&k<=80?hr[k]:0,y=k&&k<=80?hi[k]:0;
        r[slot]=sat((int64_t)x+(j<=128?-ni[k]:ni[k]));
        im[slot]=sat((int64_t)nr[k]+(j<=128?(int64_t)y:-(int64_t)y));
    }
}
static void check_spectrum(void){
    unsigned small=0,large=0;
    for(int n=0;n<512;n++){
        int32_t b[24],hr[81],hi[81],r[256],im[256],rr[256],ii[256];
        uint32_t frame=n==0?0:n==1?UINT32_MAX:random_word();
        for(int j=0;j<24;j++)
            b[j]=n%4==0?-20*4194304:n%4==1?4*4194304:(int32_t)(random_word()>>4)-134217728;
        for(int j=0;j<=80;j++){
            hr[j]=n%4==0?0:n%4==1?INT32_MAX:(int32_t)random_word();
            hi[j]=n%4==0?0:n%4==1?INT32_MIN:(int32_t)random_word();
        }
        uint32_t units=pack_noise(r,im,frame,b,hr,hi);
        reference(rr,ii,frame,b,hr,hi);
        uint64_t sum=0;
        for(int k=0;k<256;k++){
            REQUIRE(r[k]==rr[k] && im[k]==ii[k]);
            sum+=(uint64_t)mag32(r[k])+mag32(im[k]);
        }
        REQUIRE(sum<=(uint64_t)units*1024);
        if(units>(0x7f000000u>>10))large++;else small++;
        fft(r,im,units);
        fft(rr,ii,UINT32_MAX); // Force the full 64-bit sum.
        for(int k=0;k<256;k++)REQUIRE(r[k]==rr[k] && im[k]==ii[k]);
    }
    REQUIRE(small && large);
    printf("SPECTRUM PASS frames=%u bins=%u fast=%u full_sum=%u\n",small+large,(small+large)*256,small,large);
}
typedef struct {
    S64Dsp *d;
    uint32_t phase;
    int32_t inc,delta;
    unsigned count;
} Ref;
static int check_pcm(void *user,const int16_t *pcm,unsigned n){
    Ref *p=user;
    REQUIRE(n==256);
    for(unsigned j=0;j<n;j++){
        p->phase+=p->inc;
        p->inc+=p->delta;
        unsigned k=p->phase>>24,t=(k+1)&255,f=(p->phase>>16)&255;
        int64_t x[2],noise=0;
        for(int side=0;side<2;side++){
            const unsigned b=(p->d->frame+1+side)&1u;
            const int32_t *w=p->d->bank[b].y[0],*z=p->d->bank[b].y[1];
            int64_t a=w[k]>>8,bb=w[t]>>8;
            x[side]=a+(((bb-a)*f)>>8);
            noise+=(((int64_t)(z[j]>>8)*noise_window[side?j:256-j])>>16)*4;
        }
        int64_t y=x[0]+(((x[1]-x[0])*j)>>8)+noise;
        int64_t v=(y*205+1024)>>11;
        REQUIRE(pcm[j]==(v>32767?32767:v< -32768?-32768:v));
        p->count++;
    }
    return 0;
}
static void check_mix(void){
    S64Dsp d={0};
    Ref p={0};
    p.d=&d;
    REQUIRE(!synth_tick(&d,UINT64_C(1)<<31,check_pcm,&p) && !p.count);
    d.frame=1;
    unsigned total=0;
    for(unsigned i=0;i<160;i++){
        unsigned cur=d.frame&1u;
        int32_t *w=d.bank[cur].y[0],*z=d.bank[cur].y[1];
        for(int j=0;j<256;j++){
            w[j]=i<8?((j+i)&1?INT32_MAX:INT32_MIN):(int32_t)random_word()>>6;
            z[j]=i<8?0:i<16?((j+i)&1?INT32_MIN:INT32_MAX):(int32_t)random_word()>>7;
        }
        if(sizeof(d.bank[0].y[0])>256*sizeof(int32_t))w[256]=w[0];
        uint64_t step=i<8?UINT64_C(1)<<31:((uint64_t)(1+(random_word()>>2))<<16);
        if(i<8)d.phase_q56=(i&1)?0xff800000u:0;
        p.phase=(uint32_t)d.phase_q56;
        p.inc=(int32_t)(d.last_step_q48>>16);
        p.delta=((int32_t)(step>>16)-p.inc)/256;
        p.count=0;
        REQUIRE(!synth_tick(&d,step,check_pcm,&p));
        REQUIRE(p.count==256 && d.phase_q56==p.phase && d.last_step_q48==step);
        total+=p.count;
        d.frame++;
    }
    printf("MIX PASS frames=160 samples=%u banks=2\n",total);
}
static int calls(void *user,const int16_t *pcm,unsigned n){
    REQUIRE(n==256 && pcm!=NULL);
    ++*(unsigned *)user;
    return 0;
}
static void check_span(void){
    static S64Tts t;
    static const uint8_t model[384]={0};
    unsigned count=0;
    t.voice.model=model;
    REQUIRE(!s64_render_span(&t,calls,&count,0) && count==0);
    REQUIRE(s64_render_span(&t,calls,&count,0)==S64_ENET);
    unsigned total=0;
    for(unsigned i=1;i<=3;i++){
        t.work.net.h[0]=(int32_t)i * 10001;
        REQUIRE(!s64_render_span(&t,calls,&count,i));
        total+=i; REQUIRE(total==count);
    }
    printf("SPAN PASS gaps=1..3 samples=%u\n",count*256);
}
static void check_phase(void){
    REQUIRE(s64_phase_init());
    unsigned top=0;
    for(unsigned k=0;k<512;k++){
        unsigned mag=0;
        for(int i=0;i<40;i++) mag+=abs(phase_map[k][i]);
        if(mag>top)top=mag;
    }
    REQUIRE(top==97438 && (uint64_t)top*17204<INT32_MAX);
    unsigned worst=0;
    for(unsigned n=0;n<1024;n++){
        int16_t q[40];
        int64_t ref[2]={0,0};
        uint32_t pos=random_word()&0x1fffffffu;
        if((pos>>20)>510)pos=511u<<20;
        unsigned k=pos>>20; if(k==511)k=510;
        for(unsigned i=0;i<40;i++){
            int32_t a=n<2?(n?140928614:-140928614):(int32_t)(random_word()>>4)-134217728;
            q[i]=(int16_t)((a+4096)>>13);
            for(int j=0;j<2;j++)ref[j]+=(int64_t)a*phase_map[k+j][i];
        }
        int32_t a=sat(QROUND(ref[0],12)),b=sat(QROUND(ref[1],12));
        int64_t y=(int64_t)a+QROUND(((int64_t)b-a)*(pos&0xfffffu),20);
        int64_t e=y-phase_at(q,pos); if(e<0)e=-e;
        REQUIRE(e<=top+1); if(e>worst)worst=(unsigned)e;
    }
    printf("PHASE PASS rows=512 L1=%u max_error_q25=%u\n",top,worst);
}
static void check_mid(void){
    unsigned count=0;
    int32_t a[112],b[112],dst[112],original[112];
    for(unsigned idx=0;idx<3;idx++)for(unsigned n=0;n<128;n++){
        for(int j=0;j<112;j++){
            a[j]=n<4?(n&1?-134217728:134217728):(int32_t)(random_word()>>4)-134217728;
            b[j]=n<4?(n&2?-134217728:134217728):(int32_t)(random_word()>>4)-134217728;
            original[j]=dst[j]=a[j]+(b[j]-a[j])/2;
        }
        lt_mid_apply(dst,a,b,idx);
        int64_t h[LT_MID_WIDTH];
        for(unsigned i=0;i<LT_MID_WIDTH;i++){
            int64_t s=(int64_t)mid_in_b[idx][i]*256;
            for(unsigned k=0;k<65;k++){
                s+=((((int64_t)a[1+k]+8192)>>14)+1536)*mid_in[idx][i][k];
                s+=((((int64_t)b[1+k]+8192)>>14)+1536)*mid_in[idx][i][65+k];
            }
            REQUIRE(s<=INT32_MAX-512 && s>=INT32_MIN);
            s=(s+512)>>10;
            h[i]=s<0?0:s>12288?12288:s;
        }
        REQUIRE(dst[0]==original[0]);
        for(unsigned j=66;j<112;j++)REQUIRE(dst[j]==original[j]);
        for(int i=0;i<65;i++){
            int64_t v=(int64_t)mid_out_b[idx][i]*1024;
            for(unsigned k=0;k<LT_MID_WIDTH;k++)v+=h[k]*mid_out[idx][i][k];
            REQUIRE(v<=INT32_MAX && v>=INT32_MIN);
            REQUIRE(dst[1+i]==original[1+i]+(v<-6710886?-6710886:v>6710886?6710886:v));
            count++;
        }
    }
    printf("MID PASS width=%u outputs=%u\n",(unsigned)LT_MID_WIDTH,count);
}
int main(void){check_mid();check_phase();check_spectrum();check_mix();check_span();return 0;}
