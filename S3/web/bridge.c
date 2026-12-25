/* The same model, portable kernels and bounded text front end as the S3.
   Do not allocate an entire utterance inside the WebAssembly module. */
#include "tts.h"
#include "tuning.h"
#include <string.h>
#define API(n) __attribute__((export_name(#n)))
static S64Tts t;
static _Alignas(16) uint8_t model[128*1024];
static _Alignas(16) LtSpeaker voices[3];
static char text[12292];
API(model_ptr) uint8_t *model_ptr(void){ return model; }
API(voices_ptr) LtSpeaker *voices_ptr(void){ return voices; }
API(text_ptr) char *text_ptr(void){ return text; }

/* All settings belong to the current WebAssembly instance. Keep the original
   neutral path bit-exact, including callers that do not invoke tune(). */
static int32_t pitch_delta;
static uint32_t pause_q16 = S64_SPEED_ONE;
API(tune) int tune(int semitones, uint32_t pause) {
    if(semitones < -5 || semitones > 5 || pause < 6554u || pause > 3u*S64_SPEED_ONE)
        return S64_ETEXT;
    /* f0 = 200 * exp(log_pitch / 2); one semitone adds 2*ln(2)/12. */
    pitch_delta = semitones * 15505440;
    pause_q16 = pause;
    return 0;
}
int32_t mini_web_pitch(int32_t log_pitch_q27) {
    if(!pitch_delta) return log_pitch_q27;
    const int64_t shifted = (int64_t)log_pitch_q27 + pitch_delta;
    return shifted < INT32_MIN ? INT32_MIN : shifted > INT32_MAX ? INT32_MAX : (int32_t)shifted;
}
unsigned mini_web_pause(unsigned hops) {
    /* One hop is the minimum duration of an audible model token.
       A telephone join is context only and never reaches this function. */
    if(pause_q16 == S64_SPEED_ONE) return hops;
    unsigned scaled = (unsigned)(((uint64_t)hops * pause_q16 + 32768u) >> 16);
    return scaled ? scaled : 1;
}
__attribute__((import_module("env"),import_name("anchor")))
extern void on_anchor(unsigned end_sample, unsigned end_of_segment);
void mini_web_anchor(unsigned end_hop, unsigned end_of_segment) {
    /* The first acoustic frame primes the wavetable. A segment with N
       predicted frames emits N-1 PCM hops, including the last transition. */
    on_anchor((end_hop - end_of_segment) * S64_HOP, end_of_segment);
}

API(start) int start(unsigned size,unsigned adapter) {
    if(size>sizeof(model) || adapter!=sizeof(LtSpeaker)) return S64_EVOICE;
    return s64_init(&t,model,size);
}
__attribute__((import_module("env"),import_name("pcm")))
extern int on_pcm(const int16_t*,unsigned);
static int sink(void *user,const int16_t *p,unsigned n){ return on_pcm(p,n); }
API(say) int say(unsigned bytes,unsigned voice,unsigned speed) {
    if(bytes>sizeof(text)-4 || voice<1 || voice>3) return S64_ELIMIT;
    memset(text+bytes,0,4);
    t.speaker = voices + voice - 1;
#ifdef LTVOX_MINI_MIDPOINT
    t.speaker_index = (uint8_t)(voice - 1);
#endif
#ifdef LTVOX_MINI_RESIDUAL03
    t.residual03 = voice == 3;
#endif
    return s64_say_n(&t,text,bytes,speed,sink,NULL);
}

void *memcpy(void *d,const void *s,size_t n){return __builtin_memcpy(d,s,n);}
void *memset(void *d,int c,size_t n){return __builtin_memset(d,c,n);}
int memcmp(const void *a,const void *b,size_t n){
    const unsigned char *x=a,*y=b;
    for(size_t j=0;j<n;j++)if(x[j]!=y[j])return (int)x[j]-y[j];
    return 0;
}
size_t strlen(const char *s){const char *p=s;while(*p)p++;return (size_t)(p-s);}
char *strchr(const char *s,int c){
    do{if((unsigned char)*s==(unsigned char)c)return (char *)s;}while(*s++);
    return NULL;
}
int strcmp(const char *a,const char *b){
    while(*a&&*a==*b){a++;b++;}
    return (int)(unsigned char)*a-(unsigned char)*b;
}

