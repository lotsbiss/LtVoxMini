/* Optional local 7-control residual over the final acoustic prediction.
 * Q12 leaf weights, Q16 normalized time, Q26 output. Interpolation is
 * linear over time and over a few spectral anchors. No speaker IDs here. */
#ifndef LT_LR_APPLY_INCLUDED
#define LT_LR_APPLY_INCLUDED
#include <stdint.h>
#include <limits.h>
static inline int32_t lr_sum(int32_t x,int32_t y){
    int64_t z=(int64_t)x+y;
    return z>INT32_MAX ? INT32_MAX : z<INT32_MIN ? INT32_MIN : (int32_t)z;
}
static inline void lr_apply(int32_t *head,const int16_t (*leaf)[7],uint16_t phase){
    unsigned u=(unsigned)phase*6;
    unsigned i=u>>16;
    int32_t w=(int32_t)(u&65535u),v[7];
    for(unsigned j=0;j<7;j++){
        int32_t a=leaf[i][j],b=leaf[i+1][j];
        v[j]=a*16384+(int32_t)(((int64_t)(b-a)*w+2)>>2);
    }
    head[0]=lr_sum(head[0],v[0]);
    head[1]=lr_sum(head[1],v[1]);
    /* 40 harmonic channels with knots 3, 10, 26. */
    for(int j=0;j<40;j++){
        int32_t e;
        if(j<=3)e=v[2];
        else if(j<10)e=v[2]+(int32_t)(((int64_t)(v[3]-v[2])*(j-3))/7);
        else if(j<26)e=v[3]+(int32_t)(((int64_t)(v[4]-v[3])*(j-10))>>4);
        else e=v[4];
        head[2+j]=lr_sum(head[2+j],e);
    }
    /* 24 aperiodic channels with knots 4, 16. */
    for(int j=0;j<24;j++){
        int32_t e=j<=4?v[5]:j>=16?v[6]:v[5]+(int32_t)(((int64_t)(v[6]-v[5])*(j-4))/12);
        head[42+j]=lr_sum(head[42+j],e);
    }
}
#endif
