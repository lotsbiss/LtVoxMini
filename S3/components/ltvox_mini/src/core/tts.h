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
/* ID 3 cannot be rhotic. Its first modifier bit denotes an internal
   telephone join. The low nine bits still select boundary embedding 3. */
#define S64_DIAL_JOIN (0x200u | 3u)
#define S64_MAX_IDS 384
#define S64_ZH_RUN 192
#define S64_RATE 24000
#define S64_HOP 256
#define S64_SPEED_ONE 65536u /* Q16, allowed range 32768..131072 */
#ifdef ESP_PLATFORM
// Owned by the single active component instance, from init to deinit.
typedef int16_t S64PhaseRow[40];
extern S64PhaseRow *s64_phase_map;
#ifdef LTVOX_MINI_S3_OPT
extern const int8_t *s64_band_weights;
#endif
#endif
typedef int (*S64Write)(void *user,const int16_t *pcm,unsigned n);

typedef struct {
    /* Fixed-point renderer. Audio uses 27 fractional bits. */
    // A 256-point wave plus independent noise. Between transforms the
    // dead bank holds at most 8 x 48 projected values for the band stack.
    union { int32_t y[2][260]; int32_t scratch[512]; } bank[2];
    int32_t prior[112], midpoint[112];
    union {int32_t noise[256]; int16_t pcm[256];} hop;
    uint64_t phase_q56,last_step_q48;
    unsigned frame;
} S64Dsp;
// Each band layer reads one prediction on either side of its center.
#define BAND_RADIUS 1
#define BAND_DELAY (BAND_RADIUS*BAND_DEPTH)
/* The phone and frame layers have five taps. Each band row corresponds to one prediction. */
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
    int32_t previous[S64_WIDTH];
    int32_t bands[BAND_DEPTH][2*BAND_RADIUS+1][LT_BANDS];
    int32_t delay[BAND_DELAY+1][LT_COARSE];
    unsigned bn;

    /* Renderer contract: Q27 log pitch, Q22 envelope, Q26 source. */
    int32_t h[S64_CONTROL];
    S64Dsp dsp;
} S64Stream;

typedef struct {
    char input[1025]; // Bounded NUL-terminated UTF-8 segment.
    uint16_t han[S64_ZH_RUN],pinned[S64_ZH_RUN];
    S64Phones py[S64_ZH_RUN];
    uint8_t flags[S64_ZH_RUN];
    _Alignas(4) unsigned char normalized[7700];
    LtControls controls;
    const char *han_start;
    char word[97];
    uint8_t phones[256];
} S64Text;
typedef struct {
    S64View voice;
    const LtSpeaker *speaker;
    unsigned count;
    uint8_t residual03, speaker_index; // speaker_index = 0, 1, 2 for 01, 02, 03.
    uint16_t active;
    _Alignas(4) uint16_t ids[S64_MAX_IDS];
    uint16_t control[S64_MAX_IDS]; // Absolute per-phone overrides, zero selects defaults.
    uint32_t pause_q16;
    int8_t pitch, render_pitch;
    union { S64Stream net; S64Text front; } work;
} S64Tts;
_Static_assert(sizeof(S64Text)<=sizeof(S64Stream),"text must fit in existing scratch");
enum { S64_OK=0, S64_EVOICE=-1, S64_ETEXT=-2, S64_ELIMIT=-3, S64_ECHAR=-4,
       S64_EPHONE=-5, S64_ENET=-6, S64_ESTOP=-7 };
int s64_init(S64Tts *t,const void *blob,size_t size);
int s64_encode(S64Tts *t,const char *utf8);
int s64_encode_window(S64Tts *,unsigned *);
int s64_encode_scoped(S64Tts *,const char *,size_t,unsigned *);
int s64_encode_n(S64Tts *t,const char *utf8,size_t bytes);
int s64_synth(S64Tts *t,uint32_t speed_q16,S64Write emit,void *user);
int s64_say_scoped(S64Tts *,const char *,size_t,uint32_t,S64Write,void *,unsigned *);
int s64_say_n(S64Tts *t,const char *utf8,size_t bytes,uint32_t speed_q16,S64Write emit,void *user);
int s64_say_text(S64Tts *t,const char *text,const LtSpeaker voices[3],unsigned voice,
                 uint32_t speed_q16,int pitch,uint32_t pause_q16,S64Write emit,void *user);
int s64_render_span(S64Tts *t,S64Write emit,void *user,unsigned hops);
#ifdef __cplusplus
}
#endif
#endif
