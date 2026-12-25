/* Fast frame/band filter. Each prediction is about two hops apart.
 * Interpolate the original five taps on three consecutive inputs and
 * fold the two half weights into the inner product. A factor 2 is left
 * in dot, hence the Q24 scale is shifted by 25. With int8 weights,
 * |dot| <= 10*128*2^31, and scale <= 2^21, the product fits int64_t.
 * Token layers retain full-rate quantization and duration prediction. */
static inline int32_t fast_gelu(int32_t x){
    uint32_t a=magnitude(x);
    int32_t r=x<0?0:x;
    if(a>=6*ONE26)return r;
    unsigned i=a>>21;
    int32_t y=gelu_table[i][0],diff=gelu_table[i+1][0]-y;
    return r+((y+(int32_t)(((int64_t)diff*((a&0x1fffffu)<<10))>>31)+8)>>4);
}
#ifdef LT_MINI_FAST
__attribute__((noipa,section(".iram1.mini_time")))
#endif
static void time_block(Model m,const int32_t *a,unsigned newest,int w,int sw,int32_t *out,int width){
    int32_t z[48],tmp[48];
    int groups=width/8;
    // Frame and tone history keep their original two-step delay.
    unsigned slots=width==48?3:5;
    unsigned right=width==48?newest:(newest+4)%5;
    const int32_t *l=a+((right+slots-2)%slots)*width;
    const int32_t *c=a+((right+slots-1)%slots)*width;
    const int32_t *r=a+right*width;
    const int8_t *q=m.q+w;
#ifdef LT_MINI_HOT
    if(w>=S64_BAND)q=m.cache+(w-S64_BAND);
#endif
    for(int g=0;g<groups;g++){
        int32_t bs=4*scale(m,sw+width+g);
        for(int i=8*g;i<8*g+8;i++){
            const int8_t *p=q+5*i;
            int64_t dot=(int64_t)l[i]*(2*p[0]+p[1])+
                        (int64_t)c[i]*(p[1]+2*p[2]+p[3])+
                        (int64_t)r[i]*(p[3]+2*p[4]);
            z[i]=clamp32(ROUND_SHIFT(dot*scale(m,sw+i),25)+q[5*width+i]*bs);
        }
    }
    normalize(m,w,sw,z,width);
    int offset=w>=S64_BAND?240+48*((w-S64_BAND)/5136):192+24*((w-S64_FRM)/S64_BLOCK);
    const int16_t (*film)[3]=m.v?m.v->film+offset:NULL;
    if(film)for(int i=0;i<width;i++)
        z[i]=clamp32((int64_t)z[i]+ROUND_SHIFT((int64_t)film[i][0]*z[i],12)+film[i][1]*16384);
    linear(m,z,w+8*width,sw+width+3*groups,width,width,tmp);
    for(int i=0;i<width;i++)tmp[i]=fast_gelu(film?adapt_add(tmp[i],film[i][2]*16384):tmp[i]);
    linear(m,tmp,w+(9+width)*width,sw+2*width+4*groups,width,width,z);
    for(int g=0;g<groups;g++){
        int32_t gs=scale(m,sw+3*width+5*groups+g);
        for(int i=8*g;i<8*g+8;i++){
            int32_t gain=gs*q[width*(2*width+10)+i];
            out[i]=clamp32(c[i]+ROUND_SHIFT((int64_t)gain*z[i],24));
        }
    }
}
