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
static void adapt_coarse(const LtSpeaker *v,const int32_t *x,int32_t *a,int32_t *h) {
    int32_t latent[8];
    for(unsigned j=0;j<8;j++)latent[j]=gelu(adapt_dot(v->frame_up[j],x,24,0));
    for(unsigned j=0;j<90;j++)a[j]=adapt_dot(v->frame_out[j],latent,8,v->frame_bias[j]);
    int64_t delta=ROUND_SHIFT(((int64_t)h[0]-12079596)*v->pitch[0],12);
    h[0]=clamp32((int64_t)h[0]+delta+v->pitch[1]*16384+a[0]);
    h[1]=adapt_add(h[1],a[1]);
}
static void adapt_source(const LtSpeaker *v,const int32_t *x,int32_t *h) {
    int32_t latent[10];
    for(unsigned j=0;j<10;j++)latent[j]=gelu(adapt_dot(v->band_up[j],x,48,0));
    for(unsigned j=0;j<112;j++)h[j]=adapt_add(h[j],adapt_dot(v->band_out[j],latent,10,v->band_bias[j]));
}

