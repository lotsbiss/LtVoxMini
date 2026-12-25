#ifndef LTVOXMINI_SPEAKER_H
#define LTVOXMINI_SPEAKER_H
#include <stdint.h>
/* One .lva file per voice. Projection weights use signed little-endian Q12.
   Frame and band projections receive the actual current network activations.
   No voice parameters are applied to rendered samples. */
typedef struct {
    int16_t film[480][3];
    int16_t token_w[24][24],token_b[24],duration_w[24],duration_b;
    int16_t frame_up[8][24],frame_out[90][8],frame_bias[90];
    int16_t band_up[10][48],band_out[112][10],band_bias[112];
    int16_t pitch[3],phase[80];
    /* A zero tone_enabled field disables the learned tone branch. */
    int16_t tone_enabled, tone[161][7];
    /* Repeated-digit controls: pitch and colour, or duration scales. */
    int16_t repeat_enabled, repeat_pitch, repeat_color[48];
} LtSpeaker;
#define LT_SPEAKER_TONE_OFFSET 9724u
#define LT_SPEAKER_REPEAT_OFFSET 11980u
#include <stddef.h>
_Static_assert(offsetof(LtSpeaker,tone_enabled)==LT_SPEAKER_TONE_OFFSET,"bad adapter prefix");
_Static_assert(offsetof(LtSpeaker,repeat_enabled)==LT_SPEAKER_REPEAT_OFFSET,"bad tone suffix");
_Static_assert(sizeof(LtSpeaker)==12080,"incompatible speaker adapter");
#endif
