/* Latent adapters operate in Q26. We widen once and round each dot product
   once. With 48 columns the worst case fits comfortably inside int64_t. */
static inline int32_t adapt_dot(const int16_t *w,const int32_t *x,unsigned n,int16_t b) {
    int64_t s=0;
    for(unsigned j=0;j<n;j++)s+=(int64_t)w[j]*x[j];
    return clamp32(ROUND_SHIFT(s,12)+(int64_t)b*16384);
}
static inline int32_t adapt_add(int32_t base,int32_t z) {
    return clamp32((int64_t)base+z);
}
static void adapt_token(const LtSpeaker *v,int32_t *x,int32_t *d) {
    int32_t y[24];
    *d=adapt_add(*d,adapt_dot(v->duration_w,x,24,v->duration_b));
    for(int i=0;i<24;i++)y[i]=adapt_add(x[i],adapt_dot(v->token_w[i],x,24,v->token_b[i]));
    memcpy(x,y,sizeof y);
}
#ifdef LTVOX_MINI_S3_OPT
_Static_assert((14+offsetof(LtSpeaker,frame_out))%16==0 &&
               (14+offsetof(LtSpeaker,band_out))%4==0 &&
               sizeof(LtSpeaker)%16==0,"voice matrix alignment");
void ltvox_mini_head8(int32_t *,const int16_t *,const int16_t *,const int16_t *,unsigned);
void ltvox_mini_head10(int32_t *,const int16_t *,const int16_t *,const int16_t *,unsigned);

// Exact split into signed 16-bit limbs. Near INT32_MAX the high limb
// would be 32768, so keep that edge case on the original scalar path.
static inline int split_latent(const int32_t *x,int16_t *lo,int16_t *hi,int n){
    for(int i=0;i<n;i++){
        if(x[i]>INT32_MAX-32768)return 0;
        lo[i]=(int16_t)x[i];
        hi[i]=(int16_t)((x[i]+32768)>>16);
    }
    return 1;
}
#endif
static void adapt_coarse(const LtSpeaker *v,const int32_t *x,int32_t *a,int32_t *h) {
    int32_t latent[8];
    for(unsigned j=0;j<8;j++)latent[j]=gelu(adapt_dot(v->frame_up[j],x,24,0));
#ifdef LTVOX_MINI_S3_OPT
    _Alignas(16) int16_t limbs[16];
    if(!((uintptr_t)v->frame_out&15) && split_latent(latent,limbs,limbs+8,8))
        ltvox_mini_head8(a,limbs,v->frame_out[0],v->frame_bias,90);
    else
#endif
        for(unsigned j=0;j<90;j++)a[j]=adapt_dot(v->frame_out[j],latent,8,v->frame_bias[j]);
    int64_t delta=ROUND_SHIFT(((int64_t)h[0]-12079596)*v->pitch[0],12);
    h[0]=clamp32((int64_t)h[0]+delta+v->pitch[1]*16384+a[0]);
    h[1]=adapt_add(h[1],a[1]);
}
static void adapt_source(const LtSpeaker *v,const int32_t *x,int32_t *h) {
    int32_t latent[10];
    for(unsigned j=0;j<10;j++)latent[j]=gelu(adapt_dot(v->band_up[j],x,48,0));
#ifdef LTVOX_MINI_S3_OPT
    int16_t split[20];
    if(!((uintptr_t)v->band_out&3) && split_latent(latent,split,split+10,10)){
        int32_t y[112];
        // Twenty bytes per row. Every fourth row uses the same 16-byte
        // alignment. Zero lanes outside the ten values suppress neighbours.
        for(unsigned g=0;g<4;g++){
            const int16_t *row=v->band_out[g];
            _Alignas(16) int16_t limbs[32]={0};
            unsigned off=((uintptr_t)row&15u)/2;
            __builtin_memcpy(limbs+off,split,20);
            __builtin_memcpy(limbs+16+off,split+10,20);
            ltvox_mini_head10(y+g,limbs,(const int16_t *)((uintptr_t)row&~(uintptr_t)15),
                              v->band_bias+g,28);
        }
        for(unsigned j=0;j<112;j++)h[j]=adapt_add(h[j],y[j]);
        return;
    }
#endif
    for(unsigned j=0;j<112;j++)h[j]=adapt_add(h[j],adapt_dot(v->band_out[j],latent,10,v->band_bias[j]));
}
