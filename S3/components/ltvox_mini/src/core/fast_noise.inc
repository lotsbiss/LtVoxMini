// Local fast noise packing. The normal and bit-reversal tables are in noise_lut.inc.
// For saturating signed x +/- y the sign of x determines the limit.
// Use the high-bit overflow test on the unsigned wrapped result.
static inline int32_t mix_add(int32_t x,int32_t y){
    int32_t v=(int32_t)((uint32_t)x+(uint32_t)y);
    return ((v^x)&(v^y))<0?(INT32_MAX^(x>>31)):v;
}
static inline int32_t mix_sub(int32_t x,int32_t y){
    int32_t v=(int32_t)((uint32_t)x-(uint32_t)y);
    return ((v^x)&(x^y))<0?(INT32_MAX^(x>>31)):v;
}
static __attribute__((noinline)) uint32_t pack_noise(int32_t *restrict r,int32_t *restrict im,
                   unsigned frame,const int32_t *restrict b,const int32_t *hr,const int32_t *hi){
    // Accumulate a conservative L1 bound in units of 1024. Each of
    // 2*129 + 2*80 inputs can contribute twice. Discarding 9 bits
    // loses less than one unit per term, including DC and Nyquist.
    // Even 418 terms of magnitude 2^31 fit this uint32_t accumulator.
    uint32_t units=418;
    unsigned back=255;
    // 129 bins rather than 257. Preserve expected noise power by scaling
    // the Q13 Gaussian coefficient by sqrt(2) in Q12 (5793).
    uint32_t state=0xc169155du + frame*0x9e3779b9u;
    if(!state)state=1;
    for(unsigned j=0;j<=128;j++){
        unsigned pos=noise_pos[2*j],ix=pos>>20;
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
        int32_t n=mulhi(env,gnoise[state&255]*5793);
        units+=mag32(n)>>9;
        if(!j || j==128){
            r[j>>7]=0;
            im[j>>7]=n;
            continue;
        }
        int32_t q=mulhi(env,gnoise[state>>24]*5793);
        units+=mag32(q)>>9;
        // Pack H + i*N directly at reverse8(j). Its negative frequency
        // lives at reverse8(256-j) = 255 - reverse8(j-1).
        unsigned dest=rev8[j];
        if(j<=80){
            int32_t x=hr[j],y=hi[j];
            units+=(mag32(x)>>9)+(mag32(y)>>9);
            r[dest]=mix_sub(x,q);im[dest]=mix_add(n,y);
            r[back]=mix_add(x,q);im[back]=mix_sub(n,y);
        }else{
            r[dest]=-q;im[dest]=n;
            r[back]=q;im[back]=n;
        }
        back=255-dest;
    }
    return units;
}
