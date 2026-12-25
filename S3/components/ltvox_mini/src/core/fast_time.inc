// One acoustic prediction spans about two original hops. Evaluate the
// five-tap filter on [left, (left+center)/2, center, (center+right)/2,
// right]. Fold those half taps into three coefficients, cached when available.
// Only frame/band blocks use the FPU. Inputs and outputs are still Q26.

static inline int32_t fast_gelu(int32_t x){
    uint32_t a=magnitude(x);
    int32_t r=x<0?0:x;
    if(a>=6*ONE26)return r;
    unsigned i=a>>21;
    int32_t y=gelu_table[i][0],diff=gelu_table[i+1][0]-y;
    return r+((y+(int32_t)(((int64_t)diff*((a&0x1fffffu)<<10))>>31)+8)>>4);
}
static __attribute__((noinline)) void MINI_HOT time_block(Model m,const int32_t *a,unsigned newest,int w,int sw,int32_t *out,int width){
    int32_t z[48]={0},tmp[48];
    float raw[48];
    int groups=width/8;
    // The pitch/trajectory pipeline still uses a five-slot delay.
    unsigned slots=width==48?3:5;
    unsigned right=width==48?newest:(newest+4)%5;
    const int32_t *l=a+((right+slots-2)%slots)*width;
    const int32_t *c=a+((right+slots-1)%slots)*width;
    const int32_t *r=a+right*width;
    const int8_t *q=m.q+w;
#ifdef LTVOX_MINI_S3_OPT
    if(w>=S64_BAND)q=s64_band_weights+(w-S64_BAND);
#endif
#ifdef LTVOX_MINI_FLASH_LOOKUP
    int block=w>=S64_BAND?48+48*((w-S64_BAND)/5136):24*((w-S64_FRM)/S64_BLOCK);
    const float (*f)[5]=lt_tap+block;
    float sum=0.0f;
    for(int i=0;i<width;i++){
        float dot=(float)l[i]*f[i][0]+(float)c[i]*f[i][1]+(float)r[i]*f[i][2];
        float v=dot*f[i][3]+f[i][4];
        raw[i]=v;sum+=v;
    }
#else
    float sum=0.0f;
    for(int g=0;g<groups;g++){
        float bs=(float)(4*scale(m,sw+width+g));
        for(int i=8*g;i<8*g+8;i++){
            const int8_t *p=q+5*i;
            float dot=(float)l[i]*(2*p[0]+p[1])+(float)c[i]*(p[1]+2*p[2]+p[3])+(float)r[i]*(p[3]+2*p[4]);
            float v=dot*((float)scale(m,sw+i)/33554432.0f)+(float)q[5*width+i]*bs;
            raw[i]=v;sum+=v;
        }
    }
#endif
    float recip=width==48?1.0f/48:1.0f/24;
    float mean=sum*recip,ss=0;
    for(int i=0;i<width;i++){float d=raw[i]-mean;raw[i]=d;ss+=d*d;}
    // Q52 epsilon keeps variance positive. Refine the reciprocal root
    // twice before folding in the learned gains and FiLM parameters.
    float var=ss*recip+45035996274.0f;
    union {float f; uint32_t u;} root={var};
    root.u=0x5f375a86u-(root.u>>1);
    float y=root.f;
    y=y*(1.5f-0.5f*var*y*y);
    y=y*(1.5f-0.5f*var*y*y);
    int offset=w>=S64_BAND?240+48*((w-S64_BAND)/5136):192+24*((w-S64_FRM)/S64_BLOCK);
    const int16_t (*film)[3]=m.v?m.v->film+offset:NULL;
    for(int g=0;g<groups;g++){
        float ws=4.0f*y*scale(m,sw+width+groups+g);
        float bs=(float)(4*scale(m,sw+width+2*groups+g));
        for(int i=8*g;i<8*g+8;i++){
            float v=raw[i]*ws*q[6*width+i]+q[7*width+i]*bs;
            if(film)v=v*((film[i][0]+4096)/4096.0f)+film[i][1]*16384.0f;
            z[i]=fclip(v);
        }
    }
    linear(m,z,w+8*width,sw+width+3*groups,width,width,tmp);
    for(int i=0;i<width;i++)tmp[i]=fast_gelu(film?adapt_add(tmp[i],film[i][2]*16384):tmp[i]);
    linear(m,tmp,w+(9+width)*width,sw+2*width+4*groups,width,width,z);
    for(int g=0;g<groups;g++){
        float gain=scale(m,sw+3*width+5*groups+g)/16777216.0f;
        for(int i=8*g;i<8*g+8;i++)
            out[i]=fclip((float)c[i]+(float)z[i]*(gain*q[width*(2*width+10)+i]));
    }
}
