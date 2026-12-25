/* Portable reference for PCM comparison. This file is never linked on C3. */
#include "tts.h"
#include <string.h>
#ifdef _WIN32
#define API __declspec(dllexport)
#else
#define API
#endif

static S64Tts ctx;
static LtSpeaker voices[3];
static int16_t *out;
static unsigned at,capacity,total_callbacks,limit;
static int sink(void *arg,const int16_t *v,unsigned len){
    (void)arg;
    if(len!=S64_HOP || at+len>capacity)return 1;
    memcpy(out+at,v,2*len);
    at+=len;
    return ++total_callbacks==limit;
}
API int openmini(const void *model,unsigned bytes,const void *sp,unsigned sp_bytes){
    if(sp_bytes!=sizeof(voices))return -100;
    memcpy(voices,sp,sizeof(voices));
    return s64_init(&ctx,model,bytes);
}
/* Expose the raw pronunciation symbols for regression tests, before synthesis.
   Invert the voice's compact embedding map only in this host-only build. */
API int encode_raw(const char *txt,uint16_t *dst,unsigned size){
    int rc=s64_encode(&ctx,txt);
    if(rc)return rc;
    if(!dst || ctx.count>size)return S64_ELIMIT;
    unsigned count=0;
    uint16_t raw[752];
    for(unsigned i=0;i<752;i++)
        if(ctx.voice.map[i>>3]&(1u<<(i&7)))raw[count++]=(uint16_t)i;
    for(unsigned i=0;i<ctx.count;i++){
        unsigned id=ctx.ids[i]&511u;
        if(id>=count)return S64_EPHONE;
        /* Preserve the optional Mandarin rhotic modifier above the raw ID. */
        dst[i]=ctx.ids[i]==S64_DIAL_JOIN?raw[id]:(uint16_t)(raw[id]|((ctx.ids[i]>>9)<<10));
    }
    return (int)ctx.count;
}
API int synth(const char *txt,unsigned voice,unsigned speed,int16_t *dst,unsigned size,unsigned stop){
    if(!txt || !dst || voice<1 || voice>3)return -101;
    ctx.speaker=voices+voice-1;
#ifdef LTVOX_MINI_RESIDUAL03
    ctx.residual03=voice==3;
#endif
    out=dst;at=total_callbacks=0;capacity=size;limit=stop;
    int rc=s64_say(&ctx,txt,speed,sink,NULL);
    return rc?rc:(int)at;
}
