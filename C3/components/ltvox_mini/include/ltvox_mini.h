#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#ifdef __cplusplus
extern "C" {
#endif
#define LTVOX_MINI_SAMPLE_RATE 24000
#define LTVOX_MINI_FRAME_SAMPLES 256
#define LTVOX_MINI_SPEED_NORMAL 65536u
typedef esp_err_t (*ltvox_mini_output_t)(void *user,const int16_t *pcm,size_t samples);
/* Single instance. Synchronous task calls only. Use 12 KiB or more stack.
 * Audio storage is valid only during the callback. Return nonzero to cancel. */
esp_err_t ltvox_mini_init(void);
esp_err_t ltvox_mini_deinit(void);
/* Inline [s0]..[s30] set absolute rate (0.6x/1x/1.5x at 0/15/30),
 * [t0]..[t10] shift by -5..+5 semitones, [p0]..[p10] scale existing
 * pauses. [r] restores this call's speed, pitch and pauses, not its voice.
 * Place controls between words or syllables. They last for this call only. */
esp_err_t ltvox_mini_say(const char *text,unsigned voice,uint32_t speed_q16,
                         ltvox_mini_output_t output,void *user);
/* Payload sizes of the two internal allocations, excluding heap overhead. */
size_t ltvox_mini_context_size(void);
size_t ltvox_mini_phase_size(void);
const char *ltvox_mini_version(void);
#ifdef __cplusplus
}
#endif
