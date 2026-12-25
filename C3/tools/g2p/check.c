/* A standalone C99 harness. Read one word per line and print phone bytes. */
#include "ltg2p.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void boundary_tests(void) {
    uint8_t out[193], other[193];
    char word[98];
    int n;
    assert(ltg2p_predict(NULL, 1, out, 193) == -1);
    assert(ltg2p_predict("a", 1, NULL, 193) == -1);
    assert(ltg2p_predict("", 0, out, 193) == -1);
    assert(ltg2p_predict("A", 1, out, 0) == -2);
    assert(ltg2p_predict("abc1", 4, out, 193) == -1);
    assert(ltg2p_predict("win'", 4, out, 193) == -1);
    assert(ltg2p_predict("'win", 4, out, 193) == -1);
    assert(ltg2p_predict("a''b", 4, out, 193) == -1);
    n = ltg2p_predict("don't", 5, out, 193);
    assert(n > 1 && n <= 10);
    assert(ltg2p_predict("DoN'T", 5, other, n) == n);
    assert(memcmp(out, other, (size_t)n) == 0);
    memset(other, 0xff, sizeof other);
    assert(ltg2p_predict("don't", 5, other, n-1) == -2);
    assert(other[n-1] == 255);
    memset(word, 'X', sizeof word);
    assert(ltg2p_predict(word, 97, out, 192) == -1);
    out[192] = 255;
    n = ltg2p_predict(word, 96, out, 192);
    assert(n > 0 && n <= 192 && out[192] == 255);
}
int main(void) {
    char word[100];
    uint8_t p[192];
    boundary_tests();
    while (fgets(word, sizeof word, stdin)) {
        int i, len = (int)strcspn(word, "\r\n");
        int n = ltg2p_predict(word, len, p, 192);
        if (n <= 0 || n > 2 * len) return 2;
        word[len] = 0;
        printf("%s", word);
        for (i = 0; i < n; ++i) printf(" %u", (unsigned)p[i]);
        putchar('\n');
    }
    return 0;
}
