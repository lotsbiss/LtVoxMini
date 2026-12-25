/* Optional causal correction. The anchor is the first unmodified log
   pitch of this same token, at the output of the band branch. */
#ifdef LR_AFFINE
static inline int32_t lr_affine(int32_t current,int32_t first,const int16_t slope[7],uint16_t phase){
    unsigned u=(unsigned)phase*6u,k=u>>16;
    int32_t frac=(int32_t)(u&65535u);
    int32_t coef=(int32_t)(((int64_t)slope[k]*(65536-frac)+(int64_t)slope[k+1]*frac+32768)>>16);
    int64_t delta=((int64_t)coef*((int64_t)current-first)+2048)>>12;
    int64_t z=current+delta;
    return z>INT32_MAX?INT32_MAX:z<INT32_MIN?INT32_MIN:(int32_t)z;
}
#endif

