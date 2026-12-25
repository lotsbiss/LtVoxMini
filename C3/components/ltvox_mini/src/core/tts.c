#include "tts.h"
#include <string.h>

int s64_phase_init(void);

/* Compare the serialized shape, including both 32-bit element counts.
 * The prefix bytes after the last field are reserved for the exporter. */
#define U16LE(value) ((value)&255), (((value)>>8)&255)
static const uint8_t bi26_shape[] = {
    U16LE(1), U16LE(LT_PREFIX), U16LE(LT_VOCAB),
    U16LE(S64_EMBED), U16LE(S64_WIDTH),
    U16LE(2), U16LE(2), U16LE(LT_WINDOW), U16LE(1),
    U16LE(LT_BASE), U16LE(LT_HARMONIC), U16LE(LT_NOISE),
    U16LE(512), U16LE(3),
    U16LE(S64_WEIGHTS), 0,0, U16LE(S64_SCALES), 0,0,
    U16LE(EXTRA_TOK), U16LE(BAND_DEPTH), U16LE(PULSE)
};
#undef U16LE

static int compatible_voice(const S64View *v) {
    const uint8_t *data = v->model;
    if (s64_bytes(v, S64_MODEL) != S64_MODEL_BYTES) return 0;
#if defined(__riscv)
    if ((uintptr_t)data % 4) return 0;
#endif
    /* S66F carries the packed binary16 variant only. The inclusive
     * range maps to 1..2^21 after expanding positive values to Q24. */
    if (!PACKED_SCALES || memcmp(data + 4, bi26_shape, sizeof bi26_shape)) return 0;
    const uint8_t *p = data + LT_SCALE_OFFSET;
    for (; p < data + S64_QOFFSET; p += 2) {
        unsigned code = p[0] | ((unsigned)p[1] << 8);
        if (code - 1u >= 0x3000u) return 0;
    }
    return 1;
}

int s64_init(S64Tts *t, const void *blob, size_t size) {
    S64View candidate;
    if (!t || !s64_open(&candidate, blob, size)) return S64_EVOICE;
    if (!compatible_voice(&candidate) || !s64_phase_init()) return S64_EVOICE;
    t->voice = candidate;
    t->count = 0;
    t->text_mode = 0;
    t->speaker = NULL;
#ifdef LT_MINI_HOT
    memcpy(t->hot, candidate.model + S64_QOFFSET + S64_BAND, sizeof t->hot);
#endif
#ifdef LTVOX_MINI_RESIDUAL03
    t->residual03 = 0;
#endif
    return S64_OK;
}

int s64_say(S64Tts *t,const char *text,uint32_t speed_q16,S64Write emit,void *user){
    int rc=s64_encode(t,text);
    return rc?rc:s64_synth(t,speed_q16,emit,user);
}

