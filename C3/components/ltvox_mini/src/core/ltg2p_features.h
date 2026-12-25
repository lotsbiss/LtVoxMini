#ifndef LTG2P_FEATURES_H
#define LTG2P_FEATURES_H
#include <stdint.h>
/* Shared train / inference encoding. 0 = word boundary, 1..26 = a..z,
   27 = apostrophe. Positions 0 and n+1 are boundary sentinels. */
enum { LTG2P_NF = 28, LTG2P_NV = 32, LTG2P_MAX_WORD = 96 };
static inline int ltg2p_vowel(unsigned c) {
    return (0x02208222u >> c) & 1u; /* a e i o u y */
}
static inline int ltg2p_runs(const uint8_t *g, int n, int j, int step,
                             uint8_t *nearest, uint8_t *dist) {
    int count = 0, d = 0, v = 0;
    *nearest = 0;
    *dist = 0;
    while (g[j] && count < 4) {
        unsigned c = g[j];
        int now = ltg2p_vowel(c);
        ++d;
        if (now && !v) {
            if (!count) {
                *nearest = (uint8_t)c;
                *dist = (uint8_t)(d > 5 ? 5 : d);
            }
            /* A final e or e+s/e+d is less likely to add a syllable. */
            if (!(c == 5 && (j == n || (j == n-1 && (g[n] == 19 || g[n] == 4)))))
                ++count;
        }
        v = now;
        j += step;
    }
    return count;
}
static inline void ltg2p_features(const uint8_t *g, int n, int i, uint8_t *x) {
    int k;
    for (k = 1; k <= 4; ++k) {
        x[2*k-2] = (i > k) ? g[i-k] : 0;
        x[2*k-1] = (i + k <= n) ? g[i+k] : 0;
    }
    x[8] = g[n];
    x[9] = g[n-1];
    x[10] = n > 2 ? g[n-2] : 0;
    x[11] = g[1];
    x[12] = (uint8_t)ltg2p_runs(g,n,i-1,-1,x+14,x+16);
    x[13] = (uint8_t)ltg2p_runs(g,n,i+1, 1,x+15,x+17);
    x[18] = (uint8_t)(x[12] + x[13]);
    x[19] = (uint8_t)(x[12]*5 + x[13]);
    x[20] = (uint8_t)(i < 9 ? i : 9);
    x[21] = (uint8_t)(n-i < 9 ? n-i : 9);
}
static inline int ltg2p_test(unsigned f, unsigned k, unsigned v) {
    (void)f;
    if (k < 28) return v == k;
    if (k == 28) return ltg2p_vowel(v);
    if (k == 29) return ltg2p_vowel(v) && v != 25;
    if (k == 30) return (0x06c47494u >> v) & 1u; /* letter subset */
    return (0x01190848u >> v) & 1u;
}
/* Sequential evidence from previously emitted units. */
static inline int ltg2p_is_vowel(unsigned p) {
    p &= 63;
    return (p >= 32 ? p <= 33 : ((0x03031c3fu >> p) & 1u));
}
static inline void ltg2p_update(uint8_t *x, unsigned u) {
    x[27] = (uint8_t)!u;
    while (u) {
        unsigned p = (u & 255u) - 1u;
        unsigned v = p & 63u;
        int isv = ltg2p_is_vowel(p);
        unsigned voiceless = v < 32 && ((0xf4082080u >> v) & 1u);
        if (isv) {
            x[22] = (uint8_t)(1 + (p >> 6));
            x[23] |= (uint8_t)((p >> 6) == 1);
            if (x[24] < 4) x[24]++;
        }
        x[25] = (uint8_t)(isv ? 1 : (voiceless ? 2 : 3));
        x[26] = (uint8_t)(isv ? 1 : (v < 32 ? v : v - 32 + 2));
        u >>= 8;
    }
}
#endif

