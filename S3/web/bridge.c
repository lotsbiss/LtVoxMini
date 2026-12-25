/* The same model, portable kernels and bounded text front end as the S3.
   Do not allocate an entire utterance inside the WebAssembly module. */
#include "tts.h"
#include <string.h>
#define API(n) __attribute__((export_name(#n)))
static S64Tts t;
static _Alignas(16) uint8_t model[128*1024];
static _Alignas(16) LtSpeaker voices[3];
static char text[12292];
API(model_ptr) uint8_t *model_ptr(void){ return model; }
API(voices_ptr) LtSpeaker *voices_ptr(void){ return voices; }
API(text_ptr) char *text_ptr(void){ return text; }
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

