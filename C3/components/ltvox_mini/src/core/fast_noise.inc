// Local fast noise packing. The normal and bit-reversal tables are in noise_lut.inc.
static __attribute__((noinline)) uint32_t pack_noise(int32_t *restrict r,int32_t *restrict im,
                   unsigned frame,const int32_t *restrict b,const int32_t *hr,const int32_t *hi){
    // Accumulate a conservative L1 bound in units of 1024. Each of
    // 2*257 + 2*80 inputs can contribute twice. Discarding 9 bits
    // loses less than one unit per term, including DC and Nyquist.
    // Even 674 terms of magnitude 2^31 fit this uint32_t accumulator.
    uint32_t units=674;
    unsigned back=511;
    // Divide the Q25 envelope by 128 and remove 13 Gaussian fraction bits.
    uint32_t state=0xc169155du + frame*0x9e3779b9u;
    if(!state)state=1;
    for(unsigned j=0;j<=256;j++){
        unsigned pos=noise_pos[j],ix=pos>>20;
        int32_t a=b[23];
        if(ix<23){
            int64_t slope=(int64_t)b[ix+1]-b[ix];
            a=(int32_t)(b[ix]+((slope*(pos&1048575u))>>20));
        }
        if(a>4*4194304)a=4*4194304;
        if(a< -20*4194304)a= -20*4194304;
        int32_t lg=(int32_t)(((int64_t)a*LOG2E_Q30)>>32);
        int sh=5-(lg>>20);
        int32_t env=exp2_q30[((uint32_t)lg>>13)&127u]>>(sh>30?30:sh<0?0:sh);
        state^=state<<13;state^=state>>17;state^=state<<5;
        int32_t n=mulhi(env,gnoise[state&255]*4096);
        units+=mag32(n)>>9;
        if(!j || j==256){
            r[j>>8]=0;
            im[j>>8]=n;
            continue;
        }
        int32_t q=mulhi(env,gnoise[state>>24]*4096);
        units+=mag32(q)>>9;
        // Pack H + i*N directly at reverse9(j). Its negative frequency
        // lives at reverse9(512-j) = 511 - reverse9(j-1).
        unsigned dest=2u*rev8[j];
        if(j<=80){
            int32_t x=hr[j],y=hi[j];
            units+=(mag32(x)>>9)+(mag32(y)>>9);
            r[dest]=sat((int64_t)x-q);im[dest]=sat((int64_t)n+y);
            r[back]=sat((int64_t)x+q);im[back]=sat((int64_t)n-y);
        }else{
            r[dest]=-q;im[dest]=n;
            r[back]=q;im[back]=n;
        }
        back=511-dest;
    }
    return units;
}
