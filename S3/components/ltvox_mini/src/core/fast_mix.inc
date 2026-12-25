static const int16_t noise_window[257]={
0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
0,10,40,89,159,249,360,493,648,825,1026,1251,1501,1778,2081,2411,
2771,3159,3577,4024,4501,5006,5539,6098,6679,7280,7896,8522,9153,9781,10400,11004,
11585,12139,12660,13144,13589,13993,14356,14678,14961,15207,15419,15600,15754,15882,15989,16077,
16148,16206,16251,16287,16315,16336,16352,16363,16371,16377,16380,16382,16383,16384,16384,16384,
16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,
16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,
16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,
16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,
16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,
16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,16384,
16384
};
// The outer 192 coefficients are exactly zero or one (Q14).
// Staging the 64-sample overlap uses the existing IFFT scratch.
// PCM16 writes at 2*j only replace earlier 32-bit noise entries.
static inline void stage_noise(int32_t *restrict mix,const int32_t *restrict a,
                        const int32_t *restrict b){
    for(unsigned j=0;j<96;j++)mix[j]=a[j]>>10;
    for(unsigned j=96;j<160;j++)mix[j]=mulhi(a[j]>>8,noise_window[256-j]*65536)
                                  +mulhi(b[j]>>8,noise_window[j]*65536);
    for(unsigned j=160;j<256;j++)mix[j]=b[j]>>10;
}
static int synth_tick(S64Dsp *d,uint64_t step,S64Write emit,void *arg){
    if(d->frame){
        unsigned cur=d->frame&1u,prev=cur^1u;
        const int32_t *w0=d->bank[prev].y[0],*w1=d->bank[cur].y[0];
        stage_noise(d->hop.noise,d->bank[prev].y[1],d->bank[cur].y[1]);
        uint32_t phase=(uint32_t)d->phase_q56;
        int32_t inc=(int32_t)(d->last_step_q48>>16);
        int32_t delta=((int32_t)(step>>16)-inc)/256;
        for(unsigned j=0;j<256;j++){
            phase+=inc;inc+=delta;
            unsigned k=phase>>24,t=k+1;
            int32_t frac=(int32_t)(((phase>>16)&255)<<23);
            int32_t a=w0[k]>>8,b=w1[k]>>8;
            a+=mulhi(2*((w0[t]>>8)-a),frac);
            b+=mulhi(2*((w1[t]>>8)-b),frac);
            int32_t signal=a+mulhi(2*(b-a),j<<23)+4*d->hop.noise[j];
#ifdef LTVOX_MINI_S3_OPT
            // +/-2^19 already saturates at the final conversion.
            __asm__("clamps %0, %1, 19":"=a"(signal):"a"(signal));
#else
            if(signal>524287)signal=524287;
            if(signal< -524288)signal= -524288;
#endif
#ifdef LTVOX_MINI_S3_OPT
            int32_t scaled;
            __asm__("mull %0,%1,%2":"=a"(scaled):"a"(signal),"a"(205));
            int32_t v=(scaled+1024)>>11;
            __asm__("clamps %0, %1, 15":"=a"(v):"a"(v));
            d->hop.pcm[j]=(int16_t)v;
#else
            int32_t v=(signal*205+1024)>>11;
            d->hop.pcm[j]=(int16_t)(v>32767?32767:v< -32768?-32768:v);
#endif
        }
        d->phase_q56=phase;
        if(emit(arg,d->hop.pcm,S64_HOP))return S64_ESTOP;
    }
    d->last_step_q48=step;
    return 0;
}
