/* Independent CMUdict-trained letter-to-sound transducer. */
#include "ltg2p.h"
#include "ltg2p_features.h"
#ifndef LTG2P_MODEL
#define LTG2P_MODEL "ltg2p_data.inc"
#endif
#include LTG2P_MODEL

static unsigned ltg2p_read16(const uint8_t *p) {
    return p[0] | ((unsigned)p[1] << 8);
}
static unsigned ltg2p_classify(int c, const uint8_t *x) {
    const uint8_t *p = ltg2p_data +
        ltg2p_read16(ltg2p_data + LTG2P_ROOTS + (c - 1) * 2);
    for (;;) {
        unsigned q = *p++, k, pass;
        if (q < LTG2P_LEAVES) return q;
        if (q < LTG2P_WIDE) q = ltg2p_read16(ltg2p_data + q * 2);
        else q = ((q - LTG2P_WIDE) << 8) | *p++;
        pass = ltg2p_test(q / 32, q % 32, x[q / 32]);
        k = *p++;
        if (k < LTG2P_LEAVES) {
            if (pass) return k;
        } else {
            if (k == 255) {
                k = ltg2p_read16(p);
                p += 2;
            } else k -= LTG2P_LEAVES;
            if (!pass) p += k;
        }
    }
}
int ltg2p_predict(const char *word, int len, uint8_t *phones, int capacity) {
    uint8_t g[LTG2P_MAX_WORD + 2], x[LTG2P_NF] = {0};
    int i, n = 0;
    if (!word || !phones || len < 1 || len > LTG2P_MAX_WORD) return -1;
    if (capacity < 1) return -2;
    g[0] = g[len+1] = 0;
    for (i = 1; i <= len; ++i) {
        int c = (unsigned char)word[i-1] | 32;
        if (c >= 'a' && c <= 'z') g[i] = (uint8_t)(c - 'a' + 1);
        else if (word[i-1] == 39 && i > 1 && i < len && g[i-1] != 27) g[i] = 27;
        else return -1;
    }
    for (i = 1; i <= len; ++i) {
        unsigned y, u;
        ltg2p_features(g, len, i, x);
        y = ltg2p_classify(g[i], x);
        u = ltg2p_read16(ltg2p_data + 2 * y);
        ltg2p_update(x, u);
        while (u) {
            if (n == capacity) return -2;
            phones[n++] = (uint8_t)((u & 255u) - 1);
            u >>= 8;
        }
    }
    if (!n) phones[n++] = LTG2P_AH;
    return n;
}
