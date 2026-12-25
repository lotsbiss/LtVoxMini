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
#if defined(__riscv) || defined(LTVOX_MINI_S3_OPT)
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
    t->speaker = NULL;
    t->speaker_index = 1;
    t->residual03 = 0;
    return S64_OK;
}

// Retry only when the bounded frontend has not emitted any PCM. Prefer
// sentence ends, then pauses, then a Han boundary. Never split UTF-8,
// decimal strings, phone numbers or English words to make a slice fit.
static size_t split_at(const char *text,size_t limit){
    size_t end=0,stop=0,han=0;
    for(size_t i=0;i<limit;){
        unsigned lead=(uint8_t)text[i];
        size_t k=lead<128?1:lead<224?2:lead<240?3:4;
        if(k>limit-i)break;
        if(k==3){
            unsigned cp=((lead&15)<<12)|((text[i+1]&63)<<6)|(text[i+2]&63);
            if(cp==0x3002||cp==0xff01||cp==0xff1f||cp==0xff1b)end=i+k;
            else if(cp==0xff0c||cp==0x3001)stop=i+k;
            else if(cp>=0x4e00&&cp<=0x9fff)han=i+k;
        }else if(lead=='\n'||lead=='!'||lead=='?'||lead==';')end=i+1;
        else if((lead==' '||lead=='\t'||lead==',')&&i&&text[i-1]!=']'&&
                !(text[i-1]>='0'&&text[i-1]<='9'))stop=i+1;
        i+=k;
    }
    return end?end:stop?stop:han;
}
int s64_say_scoped(S64Tts *t,const char *text,size_t left,uint32_t speed_q16,S64Write emit,void *user,unsigned *lang){
    if(!text||!left)return S64_ETEXT;
    while(left){
        size_t n=left;
        int rc;
        while((rc=s64_encode_scoped(t,text,n,lang))==S64_ELIMIT){
            n=split_at(text,n>1024?1024:n/2);
            if(!n)return S64_ELIMIT;
        }
        if(rc)return rc;
        rc=s64_synth(t,speed_q16,emit,user);
        if(rc)return rc;
        text+=n;
        left-=n;
        while(left&&(*text==' '||*text=='\t'||*text=='\r'||*text=='\n')){++text;--left;}
    }
    return S64_OK;
}

int s64_say_n(S64Tts *t,const char *text,size_t n,uint32_t speed,S64Write emit,void *user){
    unsigned lang=0;
    return s64_say_scoped(t,text,n,speed,emit,user,&lang);
}
