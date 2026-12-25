static int synth_hops(S64Dsp *d,uint64_t step,unsigned hops,S64Write emit,void *arg){
    // Bridge consecutive neural predictions with a continuous Q32
    // oscillator and a frequency ramp. Emit every 256-sample hop.
    if(d->frame){
        if(!hops)return S64_ENET;
        unsigned cur=d->frame&1u,prev=cur^1u;
        const int32_t *w0=d->bank[prev][0],*w1=d->bank[cur][0];
        const int32_t *n0=d->bank[prev][1],*n1=d->bank[cur][1];
        uint32_t phase=d->phase_q32;
        int32_t inc=(int32_t)(d->last_step_q48>>16);
        int32_t delta=((int32_t)(step>>16)-inc)/(int32_t)(256*hops);
        uint32_t fade=0,df=(1u<<22)/hops;
        for(unsigned h=0;h<hops;h++){
            unsigned off=(h&1u)*256;
            for(unsigned j=0;j<256;j++){
                phase+=inc;
                inc+=delta;
                unsigned k=phase>>23,t=(k+1)&511;
                int32_t frac=(int32_t)(((phase>>15)&255)<<23);
                int32_t a=w0[k]>>8,b=w1[k]>>8;
                // MULH retains the required eight fraction bits even at
                // opposite signed extremes of two adjacent table entries.
                a+=mulhi(2*((w0[t]>>8)-a),frac);
                b+=mulhi(2*((w1[t]>>8)-b),frac);
                a+=n0[off+j]>>8;
                b+=n1[off+j]>>8;
                // Shift the unsigned 8-bit fraction into a positive Q31
                // multiplier. Extracting the high product is exact here.
                int32_t f=(int32_t)((fade>>22)<<23);
                int32_t signal=a+(int32_t)(((int64_t)((b-a)*2)*f)>>32);
                // Bound the Q19 input outside the PCM saturation range.
                if(signal>524288)signal=524288;
                if(signal< -524288)signal= -524288;
                int32_t v=(signal*205+1024)>>11;
                d->hop.pcm[j]=(int16_t)(v>32767?32767:v< -32768?-32768:v);
                fade+=df;
            }
            if(emit(arg,d->hop.pcm,S64_HOP))return S64_ESTOP;
        }
        d->phase_q32=phase;
    }
    d->last_step_q48=step;
    return 0;
}
