#ifndef LTG2P_H
#define LTG2P_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum ltg2p_base {
    LTG2P_AA, LTG2P_AE, LTG2P_AH, LTG2P_AO, LTG2P_AW, LTG2P_AY,
    LTG2P_B, LTG2P_CH, LTG2P_D, LTG2P_DH, LTG2P_EH, LTG2P_ER,
    LTG2P_EY, LTG2P_F, LTG2P_G, LTG2P_HH, LTG2P_IH, LTG2P_IY,
    LTG2P_JH, LTG2P_K, LTG2P_L, LTG2P_M, LTG2P_N, LTG2P_NG,
    LTG2P_OW, LTG2P_OY, LTG2P_P, LTG2P_R, LTG2P_S, LTG2P_SH,
    LTG2P_T, LTG2P_TH, LTG2P_UH, LTG2P_UW, LTG2P_V, LTG2P_W,
    LTG2P_Y, LTG2P_Z, LTG2P_ZH, LTG2P_BASE_COUNT
};
#define LTG2P_BASE(p) ((p) & 63u)
#define LTG2P_STRESS(p) ((p) >> 6)

/* ASCII letters with optional internal apostrophes. No terminator required.
   Each output byte is base | (stress << 6). Consonants have stress 0.
   Returns a positive phone count, -1 for malformed input or length
   outside 1..96, -2 for insufficient capacity. Discard any partial output on failure. */
int ltg2p_predict(const char *word, int len, uint8_t *phones, int capacity);

#ifdef __cplusplus
}
#endif
#endif

