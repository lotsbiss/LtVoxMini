#pragma once

/* Inline UTF-8 controls for all voices. [*zh] / [*us] set language
 * priority for the rest of the request. [*cn]32 / [*en]10 / [*num]32
 * affect one number. [*py=hang2] followed immediately by a Han
 * character supplies one syllable (tone 1..5, v or umlaut u). */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LTVOX_MINI_CN6             1
#define LTVOX_MINI_VOICE_DEFAULT   2u
#define LTVOX_MINI_SAMPLE_RATE     24000
#define LTVOX_MINI_FRAME_SAMPLES   256
#define LTVOX_MINI_SPEED_NORMAL    65536u

/** Synchronous sink, called on CPU0. The buffer expires on return.
 *  A non-ESP_OK result stops synthesis and is returned unmodified to the caller.
 */
typedef esp_err_t (*ltvox_mini_output_t)(void *user, const int16_t *pcm, size_t samples);

typedef struct {
    bool use_psram;       /**< Put the synthesis context and phase table in external RAM. */
    bool use_caller_task; /**< Caller handles synthesis on a task pinned to CPU0. */
} ltvox_mini_config_t;

/** Create one instance. NULL selects internal RAM and a private CPU0 worker.
 *  Calls are task-only. Concurrent or recursive use returns ESP_ERR_INVALID_STATE.
 */
esp_err_t ltvox_mini_init(const ltvox_mini_config_t *config);

/** Speak one NUL-terminated UTF-8 utterance at normal speed. Blocks until done.
 *  Long text is split automatically. If a token cannot fit, the call returns
 *  ESP_ERR_INVALID_SIZE. Earlier segments may already have reached the callback.
 */
esp_err_t ltvox_mini_say(const char *text, ltvox_mini_output_t output, void *user);

/** As above, with speed in Q16 from 32768 (0.5x) to 131072 (2x). */
esp_err_t ltvox_mini_say_at_speed(const char *text, uint32_t speed_q16,
                                  ltvox_mini_output_t output, void *user);

/** Select voice 1..3 and a Q16 speed. The default voice is 2.
 *  Inline [01], [02], [03] tags switch voices for the rest of this call.
 */
esp_err_t ltvox_mini_say_voice(const char *text, unsigned voice, uint32_t speed_q16,
                               ltvox_mini_output_t output, void *user);

/** Release the worker and context. A new init may follow. */
esp_err_t ltvox_mini_deinit(void);

#ifdef __cplusplus
}
#endif
