/* LtVoxMini excitation. No history or implicit stream cursor.
   Each multiply is by an odd integer, the shifts fold high bits downward
   and the rotation crosses the two output lanes. Each operation is a
   permutation of uint32_t. For any one lane the input addresses visit
   every 32-bit value before repeating. The four constants below are
   floor(fract(ln(p))*2^32) | 1 for p = 3,7,17,13 respectively. */
static inline uint32_t scatter32(uint32_t x){
    uint32_t a=(x^(x>>15))*UINT32_C(0x193ea7ab);
    uint32_t b=(a<<13)|(a>>19);
    uint32_t c=(b^(b>>12))*UINT32_C(0xf2272ae3);
    return c^(c>>16);
}
static inline uint32_t excitation_origin(uint32_t frame){
    return scatter32(frame+UINT32_C(0xd54d783f));
}
/* Addresses 0..256 are complex noise, 257..336 are harmonic phase,
   337..416 are reserved for optional gain fluctuations. */
static inline uint32_t excitation_at(uint32_t origin,uint32_t address){
    return scatter32(origin+address*UINT32_C(0x90a08567));
}

/* Signed spread in Q26. The first knot is one spacing above DC,
   which stays fixed. Interpolate before clipping the spread. */
static inline int32_t spread_q26(const int32_t *knots,unsigned length,
                                uint32_t pos_q16,int32_t cap){
    unsigned right=pos_q16>>16;
    int64_t value;
    if(right>=length){
        value=knots[length-1];
    }else{
        int64_t lo=right?knots[right-1]:0;
        int64_t gap=knots[right]-lo;
        value=lo+QROUND(gap*(pos_q16&65535u),16);
    }
    if(value>cap)return cap;
    if(value< -cap)return -cap;
    return (int32_t)value;
}

/* Uniform midpoint sampling in [-sqrt(3),sqrt(3)]: Q16 * Q14 -> Q30.
   The largest coefficient is 65535*28378, safely within int32_t. */
static inline int32_t scatter_gain(uint32_t word){
    int32_t centered=(int32_t)(word>>16)*2-65535;
    return centered*28378;
}
static inline int32_t phase_scatter(const int32_t *p,uint32_t hz_q16,
                                    unsigned harmonic,uint32_t frame){
    int32_t spread=spread_q26(p,6,hz_q16/1000u,110729626); /* 1.65 rad */
    uint32_t word=excitation_at(excitation_origin(frame),256u+harmonic);
    return (int32_t)QROUND((int64_t)spread*scatter_gain(word),31); /* Q25 */
}
#if PULSE
static inline int32_t pulse_scatter(const int32_t *p,uint32_t hz_q16,
                                    unsigned harmonic,uint32_t frame){
    int32_t spread=spread_q26(p,4,hz_q16/1500u,36909875); /* 0.55 */
    uint32_t word=excitation_at(excitation_origin(frame),336u+harmonic);
    return (int32_t)QROUND((int64_t)spread*scatter_gain(word),26); /* Q30 */
}
#endif

#include "noise_lut.inc"
