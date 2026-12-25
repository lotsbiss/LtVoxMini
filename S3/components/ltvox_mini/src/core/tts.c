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
    t->active = 0;
    t->pitch = t->render_pitch = 0;
    t->pause_q16 = S64_SPEED_ONE;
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
/* Between phrases consume overrides interleaved with whitespace. Only
 * the original speaker tags and the original size limits may split PCM. */
static size_t skip_controls(S64Tts *t,const char *text,size_t n){
    size_t i=0;
    while(i<n){
        if(strchr(" \t\r\n",text[i])){++i;continue;}
        unsigned k=s64_parse_control(text+i,n-i,&t->active);
        if(!k)break;
        i+=k;
    }
    return i;
}

int s64_say_scoped(S64Tts *t,const char *text,size_t left,uint32_t speed_q16,
                   S64Write emit,void *user,unsigned *lang){
    if(!t||!text||!left)return S64_ETEXT;
    while(left){
        S64Text *f=&t->work.front;
        size_t used,n=s64_strip(&f->controls,f->input,text,left,t->active,&used);
        int rc=used==left?s64_encode_window(t,lang):S64_ELIMIT;
        size_t limit=used<left?n:n/2;
        while(rc==S64_ELIMIT){
            // Match the unmarked input's split policy even for dense tags.
            n=split_at(f->input,limit);
            if(!n)return S64_ELIMIT;
            size_t raw=s64_raw_bytes(text,used,n);
            s64_strip(&f->controls,f->input,text,raw,t->active,&used);
            rc=s64_encode_window(t,lang);
            limit=n/2;
        }
        if(rc)return rc;
        rc=s64_synth(t,speed_q16,emit,user);
        if(rc)return rc;
        text+=used;
        left-=used;
        size_t extra=skip_controls(t,text,left);
        text+=extra;left-=extra;
    }
    return S64_OK;
}

int s64_say_n(S64Tts *t,const char *text,size_t n,uint32_t speed,S64Write emit,void *user){
    if(!t)return S64_ETEXT;
    unsigned lang=0;
    t->active=0;t->pitch=0;t->pause_q16=S64_SPEED_ONE;
    return s64_say_scoped(t,text,n,speed,emit,user,&lang);
}

static unsigned voice_tag(const char *p,size_t n){
    if(n>=4 && p[0]=='[' && p[1]=='0' && p[2]>='1' && p[2]<='3' && p[3]==']')return 4;
    if(n>=8 && (uint8_t)*p==0xe3 && !memcmp(p,"【0",4) && p[4]>='1' &&
       p[4]<='3' && !memcmp(p+5,"】",3))return 8;
    return 0;
}

/* Shared board and Web text path. A new call resets all request-local
 * controls. Speaker changes retain both the language and the overrides. */
int s64_say_text(S64Tts *t,const char *text,const LtSpeaker voices[3],unsigned voice,
                 uint32_t speed_q16,int pitch,uint32_t pause_q16,S64Write emit,void *user){
    if(!t||!text||!voices||!emit||voice<1||voice>3||pitch< -5||pitch>5||
       pause_q16<6554u||pause_q16>3*S64_SPEED_ONE||
       speed_q16<S64_SPEED_ONE/2||speed_q16>2*S64_SPEED_ONE)return S64_ETEXT;
    t->active=0;t->pitch=pitch;t->pause_q16=pause_q16;
    unsigned lang=0;
    int spoken=0;
    const char *p=text,*limit=text+strlen(text);
    while(p<limit){
        unsigned k=voice_tag(p,(size_t)(limit-p));
        if(k){voice=(unsigned)(p[k==4?2:4]-'0');p+=k;continue;}
        const char *end=p;
        while(end<limit&&!voice_tag(end,(size_t)(limit-end)))++end;
        p+=skip_controls(t,p,(size_t)(end-p));
        while(end-p>=5 && (!memcmp(p,"[*us]",5)||!memcmp(p,"[*zh]",5))){
            lang=p[2]=='u'?2:1;
            p+=5;
            p+=skip_controls(t,p,(size_t)(end-p));
        }
        if(p<end){
            t->speaker=voices+voice-1;
#ifdef LTVOX_MINI_MIDPOINT
            t->speaker_index=(uint8_t)(voice-1);
#endif
#ifdef LTVOX_MINI_RESIDUAL03
            t->residual03=voice==3;
#endif
            int rc=s64_say_scoped(t,p,(size_t)(end-p),speed_q16,emit,user,&lang);
            if(rc)return rc;
            spoken=1;
        }
        p=end;
    }
    return spoken?S64_OK:S64_ETEXT;
}
