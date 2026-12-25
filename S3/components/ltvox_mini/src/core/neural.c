/* LtVoxMini BI26. Group-scaled int8 kernels feed a bounded streaming network. */
#include "tts.h"
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define MINI_HOT IRAM_ATTR
#else
#define MINI_HOT
#endif
#include "gelu.inc"
#include "rcolor.inc"
#include <limits.h>
#include <string.h>
#define ROUND_SHIFT(x,n) (((x)+(INT64_C(1)<<((n)-1)))>>(n))
#define H S64_WIDTH
#define G S64_GROUPS
#define ONE26 INT32_C(67108864)
typedef struct {const int8_t *q; const uint8_t *s; const LtSpeaker *v;} Model;

/* Reuse the renderer's exp2/log2 kernels. */
int s64_duration(int32_t ld,uint32_t speed_q16);
int32_t s64_log_duration(unsigned d);
#ifdef LTVOX_MINI_WEB
extern void mini_web_anchor(unsigned end_hop,unsigned end_of_segment);
#endif

static inline uint32_t phone_speed(uint16_t c,uint32_t fallback){
    unsigned level=c&LT_SPEED_MASK;
    if(!level)return fallback;
    --level;
    unsigned factor=level<=15?90+4*level:75+5*level;
    return (factor*65536u+75u)/150u;
}

static unsigned pause_hops(unsigned hops,uint16_t c,uint32_t fallback){
    static const uint16_t percent[]={10,20,34,52,74,100,130,165,205,250,300};
    unsigned level=c>>LT_PAUSE_SHIFT;
    uint32_t scale=level?(percent[level-1]*65536u+50u)/100u:fallback;
    if(scale==S64_SPEED_ONE)return hops;
    unsigned scaled=(unsigned)(((uint64_t)hops*scale+32768u)>>16);
    return scaled?scaled:1;
}

static inline int32_t clamp32(int64_t v){
    return v>INT32_MAX?INT32_MAX:v<INT32_MIN?INT32_MIN:(int32_t)v;
}
static inline uint32_t magnitude(int32_t x){
    return x<0?0u-(uint32_t)x:(uint32_t)x;
}
static inline int32_t scale(Model m,unsigned i){
#if PACKED_SCALES
    /* Positive binary16 times 2^24, exact including subnormals.
       s64_init rejects values outside [1, 2^21]. No FP arithmetic. */
    uint16_t code;
#if defined(__riscv) || defined(LTVOX_MINI_S3_OPT)
    // The embedded scale table starts at a 4-byte boundary. A halfword
    // load avoids the non-inlined memcpy from IDF's -fno-builtin-memcpy.
    typedef uint16_t alias16 __attribute__((may_alias));
    code=((const alias16 *)(const void *)m.s)[i];
#else
    memcpy(&code,m.s+2*i,2);
#endif
    unsigned exponent=code>>10;
    return exponent?(int32_t)((1024u+(code&1023u))<<(exponent-1)):code;
#elif defined(__riscv)
    /* S66F + 20 byte header + 384 byte prefix are word aligned. */
    typedef uint32_t alias32 __attribute__((may_alias));
    return (int32_t)((const alias32 *)(const void *)m.s)[i];
#else
    int32_t u;
    memcpy(&u,m.s+4*i,4);
    return u;
#endif
}
/* Exact round-to-even(127*a/peak) with a single divide per vector.
   n = 127*floor(a/2^s) < 127*2^24.  den = ceil(peak/2^s).
   inv=floor((2^32-1)/den).  mulhu(n,inv) cannot exceed the target.
   The reciprocal approximation loses <= n/2^32 < 127/256.  When s>0
   the initial reduction loses <254/2^23, otherwise it is exact.
   Including the final floor the total deficit stays below 1.5, so
   we only need one correction. r < 1.5 * 2^31, even for INT32_MIN. */
#ifdef LTVOX_MINI_S3_OPT
uint32_t ltvox_mini_quant(const int32_t *x,int8_t *q,int n);
#define quant ltvox_mini_quant
#else
static uint32_t quant(const int32_t *x,int8_t *q,int n){
    uint32_t peak=0;
    for(int i=0;i<n;i++){
        uint32_t a=magnitude(x[i]);
        if(a>peak)peak=a;
    }
    if(!peak){memset(q,0,n);return 0;}
    unsigned s=0;
    while((peak>>s)>0xffffffu)++s;
    uint32_t den=((peak-1)>>s)+1;
    uint32_t inv=UINT32_MAX/den;
    for(int i=0;i<n;i++){
        uint32_t a=magnitude(x[i]);
        uint32_t z=(uint32_t)(((uint64_t)((a>>s)*127u)*inv)>>32);
        uint32_t r=a*127u-z*peak;
        z+=(r>peak/2 || (r==peak/2 && !(peak&1) && (z&1)));
        q[i]=(int8_t)(x[i]<0?-(int)z:(int)z);
    }
    return peak+(peak+63)/127;
}
#endif
static inline int32_t fclip(float x){
    return x>=2147483648.0f?INT32_MAX:x<=-2147483648.0f?INT32_MIN:(int32_t)x;
}
#ifdef LTVOX_MINI_FLASH_LOOKUP
#include "lt_band_scale.inc"
#endif
static inline int32_t approximate(int32_t acc,float sx,float w,int32_t b){
    return fclip((float)acc*(sx*(float)w)+(float)(b*4));
}
static inline int32_t dequant(Model m,int32_t acc,uint32_t sx,unsigned i,int32_t bias){
    /* sx <= 2^31*128/127, weight scale <= 2^21, abs(dot) < 2^20.
       Move ten low bits ahead of the product to keep a signed guard bit. */
    int64_t coeff=((uint64_t)sx*(uint32_t)scale(m,i)+512)>>10;
    return clamp32(ROUND_SHIFT(acc*coeff,21)+(int64_t)bias*4);
}
#ifdef LTVOX_MINI_S3_OPT
void ltvox_mini_dot48(int32_t *dst,const int8_t *x,const int8_t *weights,unsigned rows);
void ltvox_mini_dot24x2(int32_t *dst,const int8_t *x,const int8_t *weights,unsigned pairs);
_Static_assert((12+20+S64_QOFFSET+S64_BAND)%16==0 &&
               (12+20+S64_QOFFSET+S64_BOUT)%16==0, "S3 band weight alignment");

// Align the small input once per matrix instead of moving the weights.
// Matrix data, including both aligned end vectors, is inside voice.s64.
static __attribute__((noipa)) void MINI_HOT product(Model m,const int8_t *x,uint32_t sx,int w,int sw,
                    int rows,int cols,int bg,int32_t *out){
    const int8_t *u=m.q+w;
    if(w>=S64_BAND)u=s64_band_weights+(w-S64_BAND);
    const int8_t *bias=u+rows*cols;
    unsigned off=(uintptr_t)u&15u;
    if(cols==48 && !off){
        ltvox_mini_dot48(out,x,u,rows);
    }else if(cols==24 && !(rows&1)){
        _Alignas(16) int8_t lanes[96]={0};
        memcpy(lanes+off,x,24);
        memcpy(lanes+48+8+off,x,24);
        ltvox_mini_dot24x2(out,lanes,u-off,rows/2);
    }else{
        for(int i=0;i<rows;i++,u+=cols){
            int32_t acc=0;
            for(int j=0;j<cols;j++)acc+=x[j]*u[j];
            out[i]=acc;
        }
    }
    // Bias scales are shared by six or eight consecutive output channels.
    // Keep token and duration projections bit-exact.
    int token=w<S64_POS || (w>=S64_EXTRA && w<S64_BAND);
    float factor=(float)sx/2147483648.0f;
#ifdef LTVOX_MINI_FLASH_LOOKUP
    if(w>=S64_BAND){
        unsigned s=(unsigned)sw-S64_SBAND;
        unsigned layer=s/180u;
        unsigned index=rows==112?480:96*layer+48*(s-180*layer>=120);
        const float (*fc)[2]=lt_fc+index;
        for(int i=0;i<rows;i++)
            out[i]=fclip((float)out[i]*(factor*fc[i][0])+fc[i][1]);
        return;
    }
#endif
    unsigned si=sw+rows;
    for(int i=0;i<rows;){
        int32_t bs=scale(m,si++);
        int end=i+bg<rows?i+bg:rows;
        if(!token){
            for(;i<end;i++)out[i]=approximate(out[i],factor,scale(m,sw+i),bias[i]*bs);
            continue;
        }
        for(;i<end;i++)out[i]=dequant(m,out[i],sx,sw+i,bias[i]*bs);
    }
}
#else
static __attribute__((optimize("O3"))) void MINI_HOT product(Model m,const int8_t *x,uint32_t sx,int w,int sw,int rows,int cols,int bg,int32_t *out){
    const int8_t *u=m.q+w;
    const int8_t *bias=u+rows*cols;
    int si=sw+rows, remaining=0, bs=0;
    for(int i=0;i<rows;i++,u+=cols){
        int32_t acc=0;
        if(cols==48||cols==24){
            for(int j=0;j<cols;j+=8){
                int l=x[j]*u[j]+x[j+1]*u[j+1]+x[j+2]*u[j+2]+x[j+3]*u[j+3];
                int r=x[j+4]*u[j+4]+x[j+5]*u[j+5]+x[j+6]*u[j+6]+x[j+7]*u[j+7];
                acc+=l+r;
            }
        }else for(int j=0;j<cols;j++)acc+=x[j]*u[j];
        if(!remaining){bs=scale(m,si++);remaining=bg;}
        --remaining;
        if(w<S64_POS || (w>=S64_EXTRA && w<S64_BAND))out[i]=dequant(m,acc,sx,sw+i,bias[i]*bs);
        else out[i]=approximate(acc,(float)sx/2147483648.0f,scale(m,sw+i),bias[i]*bs);
    }
}
#endif
// Avoid duplicating the hot projection and interpolation paths at
// each call site. S3 typically has only 16 KiB of instruction cache.
#ifdef LTVOX_MINI_S3_OPT
__attribute__((noipa))
#endif
static void linear(Model m,const int32_t *x,int w,int sw,int rows,int cols,int32_t *out){
    _Alignas(16) int8_t q[48];
    uint32_t s=quant(x,q,cols);
    product(m,q,s,w,sw,rows,cols,rows==66?6:8,out);
}
/* Nearest integer sqrt by descending Newton iteration. */
static uint32_t root(uint64_t x){
#ifdef LTVOX_MINI_S3_OPT
    // Same power-of-four bracket as the scalar loop. The variance
    // is positive (epsilon) and < 2^59 after the guard-bit shift.
    uint32_t hi=(uint32_t)(x>>32);
    unsigned bits=hi?64u-__builtin_clz(hi):32u-__builtin_clz((uint32_t)x);
    uint32_t r=1u<<((bits+1)/2);
#else
    uint64_t t=x;
    uint32_t r=1;
    while(t){t>>=2;r<<=1;}
#endif
    for(;;){
        uint32_t y=(r+(uint32_t)(x/r))>>1;
        if(y>=r)return r+(x-(uint64_t)r*r>r);
        r=y;
    }
}
static void normalize(Model m,int w,int sw,int32_t *z,int width){
    int64_t sum=0;
#ifdef LTVOX_MINI_S3_OPT
    int32_t lo=INT32_MAX,hi=INT32_MIN;
    for(int i=0;i<width;i++){
        sum+=z[i];
        lo=z[i]<lo?z[i]:lo;
        hi=z[i]>hi?z[i]:hi;
    }
#else
    for(int i=0;i<width;i++)sum+=z[i];
#endif
    int32_t mean=(int32_t)((sum+(sum<0?-width/2:width/2))/width);
    uint64_t ss=0;
    /* Shift only when required to fit all H squares in uint64_t. */
    unsigned sh=0;
#ifdef LTVOX_MINI_S3_OPT
    // Only the extreme deviations can set the guard-bit requirement.
    while((((int64_t)hi-mean)>>sh)>536870911 ||
          (((int64_t)lo-mean)>>sh)<-536870912)++sh;
    if(!sh){
        for(int i=0;i<width;i++){
            int32_t e=z[i]-mean;
            ss+=(uint64_t)((int64_t)e*e);
        }
    }
#else
    for(int i=0;i<width;i++){
        int64_t e=(int64_t)z[i]-mean;
        while((e>>sh)>536870911 || (e>>sh)<-536870912)++sh;
    }
#endif
#ifdef LTVOX_MINI_S3_OPT
    if(sh)
#endif
    {
        for(int i=0;i<width;i++){
            int32_t e=(int32_t)(((int64_t)z[i]-mean)>>sh);
            ss+=(uint64_t)((int64_t)e*e);
        }
    }
    uint64_t variance=(ss+width/2)/width+(UINT64_C(45035996274)>>(2*sh)); /* eps=1e-5 */
    uint32_t den=root(variance)<<sh;
    int64_t inv=((INT64_C(1)<<54)+den/2)/den;
#ifdef LTVOX_MINI_S3_OPT
    for(int g=0;g<width/8;g++){
        int32_t ws=scale(m,sw+width+width/8+g);
        int32_t bs=scale(m,sw+width+2*(width/8)+g);
        for(int i=g*8;i<g*8+8;i++){
            int32_t nw=m.q[w+6*width+i]*ws;
            int32_t nb=m.q[w+7*width+i]*bs;
            int64_t norm=ROUND_SHIFT(((int64_t)z[i]-mean)*inv,28);
            z[i]=clamp32(ROUND_SHIFT(norm*nw,24)+(int64_t)nb*4);
        }
    }
#else
    for(int i=0;i<width;i++){
        int32_t nw=m.q[w+6*width+i]*scale(m,sw+width+width/8+i/8);
        int32_t nb=m.q[w+7*width+i]*scale(m,sw+width+2*(width/8)+i/8);
        int64_t norm=ROUND_SHIFT(((int64_t)z[i]-mean)*inv,28);
        z[i]=clamp32(ROUND_SHIFT(norm*nw,24)+(int64_t)nb*4);
    }
#endif
}
/* Hermite interpolation of the even correction GELU(x)-max(x,0). */
#ifdef LTVOX_MINI_S3_OPT
__attribute__((noipa))
#endif
static int32_t gelu(int32_t x){
    uint32_t a=magnitude(x);
    int32_t relu=x<0?0:x;
    if(a>=6*ONE26)return relu;
    unsigned i=a>>21;
    int32_t f=(int32_t)(a&0x1fffffu);
    int32_t y=gelu_table[i][0],m=gelu_table[i][1];
    int32_t d=gelu_table[i+1][0]-y,n=gelu_table[i+1][1];
    // Over the 192 table intervals, |y|+|m|+|3d-2m-n|+|m+n-2d|
    // plus four rounding units is <= 182983748. Each stage fits int32.
    // Keep the products wide, using a single signed 32x32 multiply.
    int32_t v=m+n-2*d;
    v=3*d-2*m-n+ROUND_SHIFT((int64_t)v*f,21);
    v=m+ROUND_SHIFT((int64_t)v*f,21);
    v=y+ROUND_SHIFT((int64_t)v*f,21);
    return relu+(int32_t)ROUND_SHIFT(v,4);
}
#include "adapter.inc"
#include "fast_time.inc"
/* The order of the FiLM rows is also our execution order: all phone
 * blocks, then the frame stack, then the wider spectral stack. */
enum { LT_FIRST_BAND = LT_PHONE_LAYERS + LT_FRAME_LAYERS };

#ifdef LTVOX_MINI_S3_OPT
__attribute__((noipa))
#endif
static void apply_layer(Model m, unsigned layer, const int32_t *ring,
                        unsigned newest, int32_t *dst) {
    unsigned w, sw, channels, film_row;
    if (layer >= LT_FIRST_BAND) {
        unsigned band = layer - LT_FIRST_BAND;
        channels = LT_BANDS;
        w = S64_BAND + band*LT_BAND_BLOCK;
        sw = S64_SBAND + band*LT_BAND_SCALES;
        film_row = LT_FIRST_BAND*H + band*LT_BANDS;
    } else {
        channels = H;
        film_row = layer*H;
        if (layer < 2) {
            w = S64_TOK + layer*S64_BLOCK;
            sw = S64_STOK + layer*S64_SBLOCK;
        } else if (layer < LT_PHONE_LAYERS) {
            w = S64_EXTRA + (layer-2)*S64_BLOCK;
            sw = S64_SEXTRA + (layer-2)*S64_SBLOCK;
        } else {
            w = S64_FRM + (layer-LT_PHONE_LAYERS)*S64_BLOCK;
            sw = S64_SFRM + (layer-LT_PHONE_LAYERS)*S64_SBLOCK;
        }
    }
    if (layer >= LT_PHONE_LAYERS) {
        time_block(m, ring, newest, w, sw, dst, channels);
        return;
    }

    /* Gather a temporal column, preserving the joint scale of all five
     * samples. Only the newest index can wrap the pointer sequence. */
    const int32_t *tap[LT_WINDOW];
    unsigned slot = newest;
    for (unsigned i = LT_WINDOW; i; --i) {
        tap[i-1] = ring + slot*channels;
        slot = slot ? slot-1 : LT_WINDOW-1;
    }
    const int8_t *coeff = m.q + w;

    const int8_t *offset = coeff + LT_WINDOW*channels;
    int32_t state[LT_BANDS], hidden[LT_BANDS];
    unsigned groups = channels/8;
    for (unsigned group = 0; group < groups; ++group) {
        int32_t bias = scale(m, sw + channels + group);
        for (unsigned c = 8*group; c < 8*(group+1); ++c) {
            int32_t window[5] = {tap[0][c], tap[1][c], tap[2][c], tap[3][c], tap[4][c]};
            int8_t bytes[5];
            uint32_t range = quant(window, bytes, LT_WINDOW);
            const int8_t *kernel = coeff + LT_WINDOW*c;
            int sum = bytes[0]*kernel[0] + bytes[1]*kernel[1] + bytes[2]*kernel[2]
                    + bytes[3]*kernel[3] + bytes[4]*kernel[4];
            state[c] = dequant(m, sum, range, sw+c, offset[c]*bias);
        }
    }
    normalize(m, w, sw, state, channels);
    const int16_t (*film)[3] = m.v ? &m.v->film[film_row] : NULL;
    if (film) {
        for (unsigned c = 0; c < channels; ++c) {
            int64_t gain = 4096 + film[c][0];
            int64_t y = ROUND_SHIFT(gain*state[c], 12);
            state[c] = clamp32(y + film[c][1]*16384);
        }
    }

    unsigned matrix = w + 8*channels;
    unsigned scales = sw + channels + 3*groups;
    linear(m, state, matrix, scales, channels, channels, hidden);
    for (unsigned c = 0; c < channels; ++c) {
        int32_t x = hidden[c];
        if (film) x = adapt_add(x, film[c][2]*16384);
        hidden[c] = gelu(x);
    }
    unsigned area = channels*(channels+1);
    linear(m, hidden, matrix+area, scales+channels+groups, channels, channels, state);
    const int8_t *skip = coeff + 8*channels + 2*area;
    const int32_t *center = tap[LT_RADIUS];
    for (unsigned group = 0; group < groups; ++group) {
        int32_t mul = scale(m, scales + 2*(channels+groups) + group);
        for (unsigned c = 8*group; c < 8*(group+1); ++c) {
            int32_t gain = mul * skip[c];
            int64_t y = ROUND_SHIFT((int64_t)state[c]*gain, 24);
            dst[c] = clamp32(y + center[c]);
        }
    }
}

/* Write directly into the next layer's ring. At the trailing boundary
 * advance the first active layer once per radius of synthetic input.
 * This excludes biased projections outside the real sequence. */
#ifdef LTVOX_MINI_S3_OPT
__attribute__((noipa))
#endif
static int tick24(Model m, int32_t (*bank)[LT_WINDOW][H], unsigned base,
                  unsigned depth, unsigned tick, unsigned pad, int32_t *row) {
    unsigned slot = tick % LT_WINDOW;
    unsigned first = pad ? (pad-1) / LT_RADIUS : 0;
    unsigned stop = tick / LT_RADIUS;
    if (stop > depth) stop = depth;
    if (pad) memset(bank[first][slot], 0, sizeof bank[first][slot]);
    else memcpy(bank[0][slot], row, sizeof bank[0][slot]);
    for (unsigned level = first; level < stop; ++level) {
        int32_t *out = level+1 < depth ? bank[level+1][slot] : row;
        apply_layer(m, base + level, bank[level][0], slot, out);
    }
    return stop == depth;
}

#include "trajectory.inc"
#include "tone_model.inc"
#ifdef LTVOX_MINI_RESIDUAL03
#include "lr_data.inc"
#include "forest_lookup.inc"
#include "residual.inc"
#include "lr_affine.inc"
_Static_assert(LR_NODE_COUNT<=128 && sizeof(lr_leaves)/sizeof(lr_leaves[0])<=128,
               "residual index must fit seven bits");
/* Nothing from the residual table is needed for the majority of frames.
   Keep the optional voice correction out of the inlined hot kernels. */
static __attribute__((noinline)) unsigned lr_route_s3(const S64Tts *t,int i,unsigned d){
    return forest_lookup(t,i,d);
}
static __attribute__((noinline)) void lr_update_s3(int32_t *h,unsigned leaf,uint16_t phase){
    lr_apply(h,lr_leaves[leaf],phase);
}
#endif
#include "dial_gate.inc"
#ifdef LT_CN51
#include "digit_frames.inc"
#endif

/* Occupy one delayed coarse row and one band input. The two projections
 * of the same context share the quantization, including its exact scale. */
static inline int32_t bounded_feature(int64_t x) {
    const int32_t limit = 2*ONE26;
    if (x < -limit) return -limit;
    if (x > limit) return limit;
    return (int32_t)x;
}

static void MINI_HOT predict(Model m, S64Stream *s, int32_t *row) {
    int32_t *coarse = s->delay[s->bn % (BAND_DELAY+1)];
    int32_t *context = row + H;
    int32_t delta[LT_COARSE], pitch[H], color[LT_SPECTRUM];
    LtMiniLatent q;
    encode_latent(&q, row);
    project_latent(m, &q, S64_HEAD, S64_SHEAD, LT_BASE, coarse);
    coarse[0] = adapt_add(coarse[0], pitch_delta(m, s, &q, row));
    project_latent(m, &q, S64_CTX, S64_SCTX, H, context);

    int64_t reference = 12079596;  /* 0.18 in the exported log-pitch domain */
    if (m.v) {
        adapt_coarse(m.v, row, delta, coarse);
        reference += m.v->pitch[2]*16384;
        if (m.v->tone_enabled)
            coarse[0] = adapt_add(coarse[0], tone_context(s, s->bn));
    }

    /* The derivative is relative to the preceding prediction. Two-hop
     * anchors use half the gain. The first sample has no predecessor. */
    const int multiplier = 3;
    int64_t current = coarse[0];
    int32_t features[3];
    features[0] = bounded_feature((current-reference)*4);
    features[1] = s->bn ? bounded_feature((current-s->prior_pitch)*multiplier) : 0;
    features[2] = bounded_feature(ROUND_SHIFT((int64_t)coarse[1],2));
    s->prior_pitch = coarse[0];
    linear(m, features, S64_PITCH, S64_SPITCH, H, 3, pitch);
    for (int i = 0; i < H; ++i)
        context[i] = gelu(adapt_add(context[i], pitch[i]));

    encode_latent(&q, context);
    project_latent(m, &q, S64_PHASE, S64_SPHASE, LT_PHASE, coarse+LT_BASE);
    project_latent(m, &q, S64_COLOR, S64_SCOLOR, LT_SPECTRUM, color);
    for (unsigned i = 0; i < LT_SPECTRUM; ++i)
        coarse[2+i] = adapt_add(coarse[2+i], color[i]);
    if (m.v)
        for (unsigned i = 2; i < LT_COARSE; ++i)
            coarse[i] = adapt_add(coarse[i], delta[i]);
}

/* The band network supplies all 112 channels. The first 90 are additive.
 * The delayed row can be the output itself on the batched path. */
static void MINI_HOT finish_bands(Model m, const int32_t *row, const int32_t *base, int32_t *dst) {
    int32_t branch[LT_SOURCE];
    linear(m, row, S64_BOUT, S64_SBOUT, LT_SOURCE, LT_BANDS, branch);
    if (m.v) adapt_source(m.v, row, branch);
    for (unsigned i = 0; i < LT_COARSE; ++i)
        dst[i] = adapt_add(base[i], branch[i]);
    memcpy(dst+LT_COARSE, branch+LT_COARSE, (LT_SOURCE-LT_COARSE)*sizeof(*dst));
}

/* Convert a complete, corrected prediction just before emission.
 * int32 shifts on the two targets are arithmetic. Inspecting the low
 * nibble rounds ties away from zero without adding to INT32_MAX. */
static inline int pack_controls(int32_t *h) {
    if ((uint32_t)h[0] + (1u<<30) >= (1u<<31)) return S64_ENET;
    h[0] *= 2;
    for (unsigned i = 1; i < LT_BASE; ++i) {
        int32_t value = h[i];
        unsigned tail = (uint32_t)value & 15u;
        h[i] = (value >> 4) + (tail >= 8u + (value < 0));
    }
    return S64_OK;
}
// Process adjacent predictions together while the band weights are hot.
// The control queue uses the worker stack. The inactive FFT bank
// holds the 48-wide intermediate rows between transforms.
#ifdef LTVOX_MINI_S3_OPT
#ifndef LTVOX_MINI_BATCH_FRAMES
#define LTVOX_MINI_BATCH_FRAMES 8
#endif
enum { BATCH = LTVOX_MINI_BATCH_FRAMES };
_Static_assert(BATCH>=1 && BATCH<=8,"choose 1 to 8 frames per batch");
#else
enum { BATCH = 1 };
#endif
#ifdef LTVOX_MINI_RESIDUAL03
/* The oldest rendered row can lag the newest frame input by four
   frame taps, BAND_DELAY band steps and another BATCH-1 queued rows.
   Retain a Q16 phase and a 7-bit leaf id until that row is consumed. */
enum { LR_CAPACITY=LT_RENDER_DELAY+BATCH };
#endif
typedef struct {
#ifdef LTVOX_MINI_RESIDUAL03
    uint32_t residual[LR_CAPACITY];
#ifdef LR_AFFINE
    int32_t first_pitch;
#endif
#endif
    unsigned used;
    // Align the original hop count with the 4 + BAND_DELAY delayed
    // predictions. Copy each value out before its ring slot is reused.
    unsigned char steps[BATCH], delay[LT_RENDER_DELAY+1];
    int32_t controls[BATCH][S64_CONTROL];
} FrameBatch;
_Static_assert(BATCH*48<=512,"band rows must fit the FFT scratch");

// Use only the dead bank between batches. All projections complete
// before the first IFFT, and the non-target bank holds the previous hop.
static inline int32_t *batch_rows(S64Dsp *d){
    return d->bank[d->frame&1u].scratch;
}
static int MINI_HOT render_batch(S64Tts *t,Model m,FrameBatch *batch,unsigned pad,S64Write write,void *arg){
    S64Stream *s=&t->work.net;
    const unsigned count=batch->used,first=s->bn-count;
    int32_t *rows=batch_rows(&s->dsp);
    // The ring index follows the global prediction number. The input
    // to each layer is delayed by the preceding layers' lookahead.
    for(unsigned j=0;j<BAND_DEPTH;j++){
        int32_t (*ring)[48]=s->bands[j];
        for(unsigned i=0;i<count;++i){
            unsigned n=first+i;
            if(n<BAND_RADIUS*j)continue;
            unsigned k=n%(2*BAND_RADIUS+1);
            int32_t *row=rows+48*i;
            if(pad>BAND_RADIUS*j+(count-1-i))memset(ring[k],0,48*sizeof(int32_t));
            else memcpy(ring[k],row,48*sizeof(int32_t));
            if(n>=BAND_RADIUS*(j+1))
                apply_layer(m, LT_FIRST_BAND+j, ring[0], k, row);
        }
    }
    // Finish every head before the first FFT overwrites the input rows.
    unsigned start=first<BAND_DELAY?BAND_DELAY-first:0;
    for(unsigned i=start;i<count;++i){
        finish_bands(m, rows+LT_BANDS*i, batch->controls[i], batch->controls[i]);
    }
    batch->used=0;
    for(unsigned i=start;i<count;++i){
        memcpy(s->h,batch->controls[i],sizeof(s->h));
#ifdef LTVOX_MINI_RESIDUAL03
        if(t->residual03){
            uint32_t meta=batch->residual[(first+i-BAND_DELAY)%LR_CAPACITY];
            unsigned leaf=(meta>>16)&127u;
            if(leaf && leaf<sizeof(lr_leaves)/sizeof(lr_leaves[0])){
#ifdef LR_AFFINE
                if(meta&(1u<<23))batch->first_pitch=s->h[0];
                s->h[0]=lr_affine(s->h[0],batch->first_pitch,lr_slope[leaf],(uint16_t)meta);
#endif
                lr_update_s3(s->h,leaf,(uint16_t)meta);
            }
        }
#endif
        int status = pack_controls(s->h);
        if (status) return status;
        t->render_pitch=(int8_t)((int)(batch->steps[i]>>2)-5);
        int rc=s64_render_span(t,write,arg,batch->steps[i]&3u);
        if(rc)return rc;
    }
    return 0;
}

static __attribute__((noinline)) int MINI_HOT submit_prediction(S64Tts *t, Model m, int32_t *row, unsigned pad,
                                    S64Write write, void *arg, FrameBatch *batch) {
    S64Stream *s = &t->work.net;
    unsigned i = batch->used;
    if (pad <= LT_FRAME_DELAY) {
        if (!tick24(m, s->timed, LT_PHONE_LAYERS, LT_FRAME_LAYERS,
                    s->clock++, pad, row)) return S64_OK;
        int32_t *band = batch_rows(&s->dsp) + i*LT_BANDS;
        memcpy(band, row, H*sizeof(*row));
        predict(m, s, band);
    }

    /* Batch storage outlives each control ring slot. Capture the ready
     * row before accepting another prediction at this clock. */
    unsigned n = s->bn++;
    if (n >= BAND_DELAY) {
        unsigned ready = n - BAND_DELAY;
        memcpy(batch->controls[i], s->delay[ready % (BAND_DELAY+1)], sizeof s->delay[0]);
        batch->steps[i] = batch->delay[ready % (LT_RENDER_DELAY+1)];
    }
    batch->used = i + 1;
    if (batch->used < BATCH && n != BAND_DELAY+1 && n != BAND_DELAY+4 &&
        pad != LT_RENDER_DELAY) return S64_OK;
    unsigned tail = pad > LT_FRAME_DELAY ? pad - LT_FRAME_DELAY : 0;
    return render_batch(t, m, batch, tail, write, arg);
}

/* Integrate the midpoint coordinate using integer quotient and
 * remainder. Only the initialization divides, even on long phones.
 * For k=0..count-1 emit round((k+1/2) * 2^26 / count). */
typedef struct {
    unsigned at, increment, error, carry;
} LtMiniPosition;

static inline LtMiniPosition start_positions(unsigned count) {
    unsigned half = (ONE26/2) / count;
    unsigned rem = (ONE26/2) - count*half;
    LtMiniPosition p = {half, 2*half, rem+count/2, 2*rem};
    if (p.error >= count) {
        p.error -= count;
        ++p.at;
    }
    if (p.carry >= count) {
        p.carry -= count;
        ++p.increment;
    }
    return p;
}

static inline int32_t next_position(LtMiniPosition *p, unsigned count) {
    unsigned current = p->at;
    p->at += p->increment;
    p->error += p->carry;
    if (p->error >= count) {
        p->error -= count;
        ++p->at;
    }
    return (int32_t)current;
}

static void timed_input(Model m, int32_t *row, const int32_t *phone,
                        int32_t a, int32_t length, const int16_t *curve) {
    const int32_t coordinate[3] = {a, ONE26-a, length};
    linear(m, coordinate, S64_POS, S64_SPOS, H, 3, row);
    for (unsigned c = 0; c < H; ++c)
        row[c] = adapt_add(row[c], phone[c]);
    if (!curve) return;
    int32_t right = (a+2048) >> 12;
    int32_t left = 16384 - right;
    for (unsigned c = 0; c < H; ++c) {
        int32_t shift = left*curve[c] + right*curve[H+c];
        row[c] = adapt_add(row[c], shift);
    }
}

int s64_synth(S64Tts *t, uint32_t speed, S64Write write, void *arg) {
    if (!t || !write || speed < S64_SPEED_ONE/2 || speed > S64_SPEED_ONE*2 ||
        t->count < 2 || t->count > S64_MAX_IDS) return S64_ETEXT;
    if (!t->voice.model) return S64_EVOICE;
    const uint8_t *weights = t->voice.model;
    const LtSpeaker *voice = t->speaker;
    Model m = {(const int8_t *)(weights+S64_QOFFSET), weights+LT_SCALE_OFFSET, voice};
    S64Stream *s = &t->work.net;
    memset(s, 0, sizeof *s);
    FrameBatch batch;
    batch.used = 0;
#ifdef LR_AFFINE
    batch.first_pitch = 0;
#endif
    unsigned dial_limit = 0;
#ifdef LT_CN51
    unsigned dial_start = 0;
#endif
    unsigned origin = 0, last = 0;
    int32_t phone[H], row[H];
    for (unsigned tick = 0; tick < t->count+LT_PHONE_DELAY; ++tick) {
        unsigned pad = tick < t->count ? 0 : tick+1-t->count;
        if (!pad) {
            unsigned raw = t->ids[tick];
            unsigned id = raw & 511u;
            if (id >= LT_VOCAB || (raw >> 9) > 8) return S64_EPHONE;
            const int8_t *embedding = m.q + S64_EMBED*id;
            uint32_t gain = (uint32_t)scale(m, id)*512u;
            product(m, embedding, gain, S64_PROJ, S64_SPROJ, H, S64_EMBED, 8, phone);
        }
        if (!tick24(m, s->phone, 0, LT_PHONE_LAYERS, tick, pad, phone)) continue;
        unsigned i = tick-LT_PHONE_DELAY;
        unsigned tag = t->ids[i];
        if (tag == S64_DIAL_JOIN) continue;  /* contextual, never voiced */

        int32_t duration;
        linear(m, phone, S64_DUR, S64_SDUR, 1, H, &duration);
        if (voice) adapt_token(voice, phone, &duration);

        if (voice && voice->repeat_enabled && tag == 100 && i >= dial_limit) {
            dial_limit = dial_end(t, i);
#ifdef LT_CN51
            dial_start = i;
#endif
        }
        int repeated = voice && voice->repeat_enabled == 1 && dial_role(t,i,dial_limit) == 3;
        const int16_t *curve = repeated ? voice->repeat_color : NULL;
        unsigned rhotic = tag >> 9;
        if (rhotic) {
            curve = rcolor[rhotic-1];
            duration = adapt_add(duration, curve[2*H]*16384);
        }
        uint16_t control=t->control[i];
        int ticks = s64_duration(duration, phone_speed(control,speed));
        if (ticks <= 0) return S64_ENET;
#ifdef LT_CN51
        if (voice && voice->repeat_enabled == 2)
            ticks = digit_frames(t, voice, ticks, i, dial_start, dial_limit);
#endif
        unsigned hops = (unsigned)ticks;
        if(tag==3)hops=pause_hops(hops,control,t->pause_q16);
        unsigned tone_level=(control>>LT_TONE_SHIFT)&15u;
        unsigned pitch=tone_level?tone_level-1:(unsigned)(t->pitch+5);
        int32_t length = s64_log_duration(hops);
        ToneInput tone = {0};
        if (voice && voice->tone_enabled) tone = tone_input(t, (int)i, length);
#ifdef LTVOX_MINI_RESIDUAL03
        unsigned leaf = t->residual03 ? lr_route_s3(t, (int)i, hops) : 0;
#endif
        unsigned count = (hops+1)/2;
        LtMiniPosition phase = start_positions(count);
        for (unsigned k = 0; k < count; ++k) {
            int32_t a = next_position(&phase, count);
            timed_input(m, row, phone, a, length, curve);
            /* Even lengths select odd hops, odd lengths select even
             * hops. Both end on hops-1. Start the first phone at zero. */
            unsigned anchor = origin + 2*k + 1 - (hops & 1);
            if (!(i | k)) anchor = 0;
            // Spacing is 0..3 hops. Carry the pitch code in the same
            // delayed byte so queued predictions retain their own pitch.
            batch.delay[s->clock % (LT_RENDER_DELAY+1)] = (uint8_t)((pitch<<2)|(anchor-last));
            last = anchor;
            if (voice && voice->tone_enabled) {
                int32_t value = tone_at(voice, tone, a);
                if (repeated)
                    value = clamp32(ROUND_SHIFT((int64_t)value*voice->repeat_pitch,12));
                s->tone_ring[s->clock % 10] = value;
            }
#ifdef LTVOX_MINI_RESIDUAL03
            if (t->residual03) {
                unsigned fraction = ((unsigned)a + 512) >> 10;
                if (fraction > UINT16_MAX) fraction = UINT16_MAX;
                unsigned meta = fraction | (leaf << 16) | ((unsigned)(k == 0) << 23);
                batch.residual[s->clock % LR_CAPACITY] = meta;
            }
#endif
            int rc = submit_prediction(t, m, row, 0, write, arg, &batch);
            if (rc) return rc;
        }
        origin += hops;
#ifdef LTVOX_MINI_WEB
        mini_web_anchor(origin,i+1==t->count);
#endif
    }

    for (unsigned pad = 1; pad <= LT_RENDER_DELAY; ++pad) {
        if (pad <= LT_FRAME_DELAY) s->tone_ring[s->clock % 10] = 0;
        int rc = submit_prediction(t, m, row, pad, write, arg, &batch);
        if (rc) return rc;
    }
    return S64_OK;
}
