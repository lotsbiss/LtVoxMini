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

static inline int32_t phase_scatter(const int32_t *p,uint32_t hz_q16,
                                    unsigned harmonic,uint32_t frame){
    int32_t spread=spread_q26(p,6,hz_q16/1000u,110729626); /* 1.65 rad */
    /* Apply the two high-word products in order to preserve the Q25 phase. */
    uint32_t mix=(frame+1u)*2654435769u+harmonic*0x6afab45du;
    mix=(mix^(mix>>16))*0x7feb352du;
    mix=(mix^(mix>>15))*0x846ca68bu;
    return mulhi(spread,mulhi((int32_t)(mix^(mix>>16)),1859775393)*2)*2;
}

#include "noise_lut.inc"
