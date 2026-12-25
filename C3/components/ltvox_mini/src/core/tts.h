/* Offline S66F speech synthesis. One non-reentrant context per active stream. */
#ifndef LTVOX_MINI_STREAM_H
#define LTVOX_MINI_STREAM_H
#include "s64_flash.h"
#include "width.h"
#include "adapter.h"
#include "controls.h"
#ifdef _MSC_VER
#define __attribute__(x)
#endif
#ifdef __cplusplus
extern "C" {
#endif
#if defined(ESP_PLATFORM) && !defined(LT_MINI_DIRECT_PHASE)
typedef int16_t S64PhaseRow[40];
extern S64PhaseRow *s64_phase_map;
#endif
/* ID 3 cannot be rhotic. Its first modifier bit denotes an internal
   telephone join. The low nine bits still select boundary embedding 3. */
#define S64_DIAL_JOIN (0x200u | 3u)
#define S64_MAX_IDS 384
#define S64_ZH_RUN 192
#define S64_RATE 24000
#define S64_HOP 256
#define S64_SPEED_ONE 65536u /* Q16, allowed range 32768..131072 */
typedef int (*S64Write)(void *user,const int16_t *pcm,unsigned n);

typedef struct {
    /* Fixed-point renderer. Audio uses 27 fractional bits. */
    /* Reuse alternate inverse transforms as the previous wavetable. */
    int32_t bank[2][2][512];
    union {int32_t harmonics[2*81]; int16_t pcm[256];} hop;
    uint32_t phase_q32;
    uint64_t last_step_q48;
    unsigned frame;
} S64Dsp;
#define BAND_RADIUS 1
#define BAND_DELAY (BAND_RADIUS*BAND_DEPTH)
/* BI26 retains full-rate phone context. Each band row corresponds to
 * one prediction, and hops records the spacing between predictions. */
enum {
    LT_PHONE_LAYERS = 2 + EXTRA_TOK,
    LT_FRAME_LAYERS = 2,
    LT_RADIUS = LT_WINDOW / 2,
    LT_FRAME_DELAY = LT_RADIUS * LT_FRAME_LAYERS,
    LT_PHONE_DELAY = LT_RADIUS * LT_PHONE_LAYERS,
    LT_RENDER_DELAY = LT_FRAME_DELAY + BAND_DELAY
};
typedef struct {
    uint32_t factor;
    int8_t code[S64_WIDTH];
} LtMiniLatent;

typedef struct {
    int32_t phone[LT_PHONE_LAYERS][LT_WINDOW][S64_WIDTH];
    int32_t timed[LT_FRAME_LAYERS][LT_WINDOW][S64_WIDTH];
    unsigned clock;
    int32_t tone_ring[10];
    int32_t prior_pitch;
    LtMiniLatent past[2];
    int32_t bands[BAND_DEPTH][2*BAND_RADIUS+1][LT_BANDS];
    int32_t delay[BAND_DELAY+1][LT_COARSE];
    unsigned bn;
    uint8_t hops[LT_RENDER_DELAY+1];
    /* Renderer contract: Q27 log pitch, Q22 envelope, Q26 source. */
    int32_t h[S64_CONTROL];
    S64Dsp dsp;
} S64Stream;

typedef struct {
    unsigned mode;
    /* Normalization and synthesis use the same transient arena. */
    uint16_t normalized[3850];
    LtControls controls;
    const char *han_start;
    char clean[LT_TEXT_BYTES+1];
    uint16_t han[S64_ZH_RUN];
#ifdef LT_CN7
    uint16_t pinned[S64_ZH_RUN];
#endif
    S64Phones py[S64_ZH_RUN];
    uint8_t flags[S64_ZH_RUN];
    char word[97];
    uint8_t phones[256];
} S64Text;
typedef struct {
    S64View voice;
#ifdef LT_MINI_HOT
    int8_t hot[S64_WEIGHTS-S64_BAND];
    LtSpeaker adapter;
#endif
    const LtSpeaker *speaker;
    unsigned count;
#ifdef LTVOX_MINI_RESIDUAL03
    uint16_t text_mode, residual03;
#else
    unsigned text_mode;
#endif
    uint16_t ids[S64_MAX_IDS];
    uint16_t control[S64_MAX_IDS]; /* Per-phone level + 1, zero inherits defaults. */
    union { S64Stream net; S64Text front; } work;
} S64Tts;
_Static_assert(sizeof(S64Text)<=sizeof(S64Stream),"frontend exceeds the stream arena");
enum { S64_OK=0, S64_EVOICE=-1, S64_ETEXT=-2, S64_ELIMIT=-3, S64_ECHAR=-4,
       S64_EPHONE=-5, S64_ENET=-6, S64_ESTOP=-7 };
int s64_init(S64Tts *t,const void *blob,size_t size);
int s64_encode(S64Tts *t,const char *utf8);
/* Caller has populated work.front.controls in clean UTF-8 coordinates. */
int s64_encode_clean(S64Tts *t,const char *utf8);
int s64_synth(S64Tts *t,uint32_t speed_q16,S64Write emit,void *user);
int s64_say(S64Tts *t,const char *utf8,uint32_t speed_q16,S64Write emit,void *user);
int s64_render_span(S64Tts *t,S64Write emit,void *user,unsigned hops);
#ifdef __cplusplus
}
#endif
#endif
