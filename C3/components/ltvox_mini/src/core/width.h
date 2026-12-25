/* LtVoxMini BI26 tensor inventory. Byte offsets are a property of the
 * exported voice, independent of the host ABI. Neither layout type below
 * is instantiated or overlaid on Flash. */
#ifndef LTVOX_MINI_BI26_LAYOUT_H
#define LTVOX_MINI_BI26_LAYOUT_H
#include <stddef.h>
#include "model_config.h"
#ifndef S64_WIDTH
#define S64_WIDTH 24
#endif
#ifndef PACKED_SCALES
#define PACKED_SCALES 0
#endif

enum {
    LT_VOCAB = 505, S64_EMBED = 24, LT_WINDOW = 5,
    LT_HARMONIC = 40, LT_NOISE = 24, LT_PHASE = 24,
    LT_SPECTRUM = LT_HARMONIC + LT_NOISE,
    LT_BASE = 2 + LT_SPECTRUM,
    LT_COARSE = LT_BASE + LT_PHASE,
    LT_SOURCE = 112, LT_BANDS = 48, LT_PITCH_HIDDEN = 8,
    LT_PREFIX = 64, LT_SCALE_OFFSET = LT_PREFIX + 2 * LT_HARMONIC * 4,
    S64_GROUPS = S64_WIDTH / 8, S64_CONTROL = LT_SOURCE + 8 * PULSE
};
_Static_assert(S64_WIDTH == 24 && LT_BANDS == 2*S64_WIDTH, "BI26 channel dimensions");

/* A temporal layer has five taps, a bias, two norm vectors, two
 * fully connected projections (each with bias) and one skip gain. */
#define LT_TAPS(c) ((LT_WINDOW+4)*(c) + 2*(c)*((c)+1))
#define LT_FACTORS(c) (3*(c) + 6*((c)/8))
enum {
    S64_BLOCK = LT_TAPS(S64_WIDTH), S64_SBLOCK = LT_FACTORS(S64_WIDTH),
    LT_BAND_BLOCK = LT_TAPS(LT_BANDS), LT_BAND_SCALES = LT_FACTORS(LT_BANDS)
};
#undef LT_TAPS
#undef LT_FACTORS

/* name, signed byte count, positive scale count. Bias groups contain
 * eight rows, except for the 66-row head which uses groups of six. */
#define LT_TENSORS(T) \
    T(VOCAB, LT_VOCAB*S64_EMBED, LT_VOCAB) \
    T(PROJ, (S64_EMBED+1)*S64_WIDTH, S64_WIDTH+S64_GROUPS) \
    T(TOK, 2*S64_BLOCK, 2*S64_SBLOCK) \
    T(DUR, S64_WIDTH+1, 2) \
    T(POS, 4*S64_WIDTH, S64_WIDTH+S64_GROUPS) \
    T(FRM, 2*S64_BLOCK, 2*S64_SBLOCK) \
    T(HEAD, LT_BASE*(S64_WIDTH+1), LT_BASE+LT_BASE/6) \
    T(CTX, S64_WIDTH*(S64_WIDTH+1), S64_WIDTH+S64_GROUPS) \
    T(PITCH, 4*S64_WIDTH, S64_WIDTH+S64_GROUPS) \
    T(COLOR, LT_SPECTRUM*(S64_WIDTH+1), LT_SPECTRUM*9/8) \
    T(TRAJ, 3*LT_PITCH_HIDDEN*(S64_WIDTH+1), 3*(LT_PITCH_HIDDEN+1)) \
    T(TOUT, LT_PITCH_HIDDEN+1, 2) \
    T(PHASE, LT_PHASE*(S64_WIDTH+1), LT_PHASE*9/8) \
    T(EXTRA, EXTRA_TOK*S64_BLOCK, EXTRA_TOK*S64_SBLOCK) \
    T(BAND, BAND_DEPTH*LT_BAND_BLOCK, BAND_DEPTH*LT_BAND_SCALES) \
    T(BOUT, LT_SOURCE*(LT_BANDS+1), LT_SOURCE*9/8)

#define LT_COEFFS(name, bytes, scales) unsigned char name[bytes];
#define LT_SIZES(name, bytes, scales) unsigned char name[scales];
typedef struct { LT_TENSORS(LT_COEFFS) } LtMiniCoefficients;
typedef struct { LT_TENSORS(LT_SIZES) } LtMiniScaleSlots;
#undef LT_COEFFS
#undef LT_SIZES

#define LT_INDEX(name, bytes, scales) \
    S64_##name = offsetof(LtMiniCoefficients,name), \
    S64_S##name = offsetof(LtMiniScaleSlots,name),
enum {
    LT_TENSORS(LT_INDEX)
    S64_AIR = sizeof(LtMiniCoefficients),
    S64_SAIR = sizeof(LtMiniScaleSlots),
    S64_WEIGHTS = S64_AIR + PULSE*8*(LT_BANDS+1),
    S64_SCALES = S64_SAIR + PULSE*9,
    S64_QOFFSET = LT_SCALE_OFFSET + S64_SCALES*(PACKED_SCALES ? 2 : 4),
    S64_MODEL_BYTES = (S64_QOFFSET + S64_WEIGHTS + 3) & ~3,
    S64_VOICE_BYTES = S64_MODEL_BYTES + 44900
};
#undef LT_INDEX
#undef LT_TENSORS

_Static_assert(S64_VOICE_BYTES == VOICE_LENGTH, "unexpected S66F section sizes");
_Static_assert(S64_WEIGHTS <= 65535 && S64_SCALES <= 65535, "BI26 tensor limits");
#endif
