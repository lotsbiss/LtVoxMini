#ifdef LTVOX_MINI_S3_OPT
// Input rows have six trailing zeros. Output rows use 16 lanes. ACCX has 40 signed bits.
// Input x is bounded by 9728, hidden activations by 12288.
// The generated weight bounds fit 32-bit sums, including biases.
_Static_assert(LT_MID_WIDTH<=16,"update vector layout for new projection");
void ltvox_mini_mid_in(int32_t *y,const int16_t *x,const int16_t *w);
void ltvox_mini_mid_out(int32_t *y,const int16_t *x,const int16_t *w);
static __attribute__((noinline)) void lt_mid_apply(int32_t *dst,const int32_t *last,const int32_t *next,unsigned speaker){
    _Alignas(16) int16_t x[136];
    int32_t sums[65];
    for(int k=0;k<65;k++){
        x[k]=(int16_t)(((last[1+k]+8192)>>14)+1536);
        x[k+65]=(int16_t)(((next[1+k]+8192)>>14)+1536);
    }
    for(unsigned k=130;k<136;k++)x[k]=0;
    ltvox_mini_mid_in(sums,x,mid_in[speaker][0]);
    for(int i=0;i<LT_MID_WIDTH;i++){
        int32_t h=(sums[i]+mid_in_b[speaker][i]*256+512)>>10;
        x[i]=(int16_t)(h<0?0:h>12288?12288:h);
    }
    for(unsigned k=LT_MID_WIDTH;k<16;k++)x[k]=0;
    ltvox_mini_mid_out(sums,x,mid_out[speaker][0]);
    for(int i=0;i<65;i++){
        int32_t v=sums[i]+mid_out_b[speaker][i]*1024;
        dst[1+i]+=v<-6710886?-6710886:v>6710886?6710886:v;
    }
}
#else
// Called only for interpolated (unobserved) 256-sample hops.
// Input Q22 for channels 1..65, output residual Q22. No F0 or timing changes.
static inline void lt_mid_apply(int32_t *dst,const int32_t *last,const int32_t *next,unsigned speaker){
    int16_t x[130], hidden[LT_MID_WIDTH];
    for (int k=0;k<65;k++){
        x[k]=(int16_t)(((last[1+k]+8192)>>14)+1536);
        x[k+65]=(int16_t)(((next[1+k]+8192)>>14)+1536);
    }
    for(int i=0;i<LT_MID_WIDTH;i++){
        int32_t sum=mid_in_b[speaker][i]*256;
        for(int k=0;k<130;k++)sum+=x[k]*mid_in[speaker][i][k];
        int32_t h=(sum+512)>>10;
        hidden[i]=(int16_t)(h<0?0:h>12288?12288:h);
    }
    for(int i=0;i<65;i++){
        int32_t sum=mid_out_b[speaker][i]*1024;
        for(int k=0;k<LT_MID_WIDTH;k++)sum+=hidden[k]*mid_out[speaker][i][k];
        dst[1+i]+=sum<-6710886?-6710886:sum>6710886?6710886:sum;
    }
}

#endif
