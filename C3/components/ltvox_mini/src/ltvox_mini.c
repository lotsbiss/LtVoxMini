#include "ltvox_mini.h"
#include "tts.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdbool.h>
#include <stdatomic.h>

extern const uint8_t mini_base[],mini_end[],mini_voices_end[];
extern const LtSpeaker mini_voices[3];
typedef struct {
    S64Tts engine;
    char part[LT_TEXT_BYTES+8];
    int64_t last_idle;
    ltvox_mini_output_t sink;
    void *user;
    esp_err_t status;
#ifdef LT_MINI_HOT
    unsigned cached_voice;
#endif
} Context;
static Context *ctx;
#ifndef LT_MINI_DIRECT_PHASE
S64PhaseRow *s64_phase_map;
#endif
static void release_memory(void){
#ifndef LT_MINI_DIRECT_PHASE
    heap_caps_free(s64_phase_map);
    s64_phase_map=NULL;
#endif
    heap_caps_free(ctx);
    ctx=NULL;
}
static atomic_flag busy=ATOMIC_FLAG_INIT;
size_t ltvox_mini_context_size(void){return sizeof(Context);}
size_t ltvox_mini_phase_size(void){
#ifdef LT_MINI_DIRECT_PHASE
    return 0;
#else
    return 512*sizeof(S64PhaseRow);
#endif
}
const char *ltvox_mini_version(void){
    return "CN7-quick";
}
esp_err_t ltvox_mini_init(void){
    if(atomic_flag_test_and_set(&busy))return ESP_ERR_INVALID_STATE;
    esp_err_t e=ESP_OK;
    if(ctx)e=ESP_ERR_INVALID_STATE;
    else if((uintptr_t)mini_voices_end-(uintptr_t)mini_voices!=sizeof(mini_voices))e=ESP_ERR_INVALID_SIZE;
    else {
        ctx=heap_caps_calloc(1,sizeof(*ctx),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        if(!ctx)e=ESP_ERR_NO_MEM;
#ifndef LT_MINI_DIRECT_PHASE
        if(ctx){
            s64_phase_map=heap_caps_aligned_alloc(16,ltvox_mini_phase_size(),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
            if(!s64_phase_map)e=ESP_ERR_NO_MEM;
        }
#endif
        if(e==ESP_OK && s64_init(&ctx->engine,mini_base,(uintptr_t)mini_end-(uintptr_t)mini_base))
            e=ESP_ERR_INVALID_CRC;
        if(e!=ESP_OK)release_memory();
    }
    atomic_flag_clear(&busy);
    return e;
}
esp_err_t ltvox_mini_deinit(void){
    if(atomic_flag_test_and_set(&busy))return ESP_ERR_INVALID_STATE;
    esp_err_t e=ctx?ESP_OK:ESP_ERR_INVALID_STATE;
    if(ctx)release_memory();
    atomic_flag_clear(&busy);return e;
}
static int emit(void *p,const int16_t *pcm,unsigned n){
    Context *c=p;
    c->status=c->sink(c->user,pcm,n);
    int64_t now=esp_timer_get_time();
    if(c->status==ESP_OK && now-c->last_idle>=100000){
        vTaskDelay(1);
        c->last_idle=esp_timer_get_time();
    }
    return c->status!=ESP_OK;
}
static int tag(const char *s){
    if(s[0]=='[' && s[1]=='0' && s[2]>='1' && s[2]<='3' && s[3]==']')return 4;
    if(!strncmp(s,"【0",4) && s[4]>='1' && s[4]<='3' && !strncmp(s+5,"】",3))return 8;
    return 0;
}
static size_t split_at(const char *p,size_t limit){
    size_t end=0,soft=0,han=0;
    for(size_t i=0;i<limit;){
        unsigned l=(uint8_t)p[i],k=l<128?1:l<224?2:l<240?3:4;
        if(k>limit-i)break;
        if(l=='[' && i+1<limit && p[i+1]=='*'){
            const char *q=memchr(p+i,']',limit-i);
            if(!q)break;
            i=q-p+1;continue;
        }
        if(k==3){
            unsigned cp=((l&15)<<12)|((p[i+1]&63)<<6)|(p[i+2]&63);
            if(cp==0x3002||cp==0xff01||cp==0xff1f||cp==0xff1b)end=i+k;
            else if(cp==0xff0c||cp==0x3001)soft=i+k;
            else if(cp>=0x4e00&&cp<=0x9fff)han=i+k;
        }else if(l=='\n'||l=='!'||l=='?'||l==';'||(l=='.'&&i+1<limit&&p[i+1]==' '))end=i+1;
        else if((l==' '||l=='\t'||l==',')&&i&&!(p[i-1]>='0'&&p[i-1]<='9'))soft=i+1;
        i+=k;
    }
    return end?end:soft?soft:han;
}
/* Select windows on the same visible UTF-8 text as an untagged request.
 * The normalizer rewrites event coordinates, so on a shorter retry strip
 * again from the original input and commit the new settings only on success. */
static esp_err_t encode_part(Context *c,const char *s,size_t bytes,unsigned lang,
                             uint16_t *active,size_t *used){
    LtControls *controls=&c->engine.work.front.controls;
    size_t prefix=lang?5:0;
    char *text=c->part+prefix;
    if(prefix)memcpy(c->part,lang==2?"[*us]":"[*zh]",5);
    for(;;){
        size_t n=s64_strip(controls,text,s,bytes,*active,used);
        size_t limit=n;
        if(*used==bytes){
            uint16_t next=s64_end(controls);
            if(prefix){
                for(unsigned j=0;j<controls->count;++j)controls->changes[j].at+=5;
            }
            int rc=s64_encode_clean(&c->engine,c->part);
            if(!rc){*active=next;return ESP_OK;}
            if(rc!=S64_ELIMIT)return ESP_ERR_INVALID_ARG;
            limit=n*3/4;
        }
        size_t visible=split_at(text,limit);
        if(!visible)return ESP_ERR_INVALID_SIZE;
        bytes=s64_raw_bytes(s,*used,visible);
    }
}
static esp_err_t run(Context *c,const char *s,unsigned v,uint32_t speed){
    uint16_t active=0;
    bool spoken=false;
    unsigned lang=0;
    c->last_idle=esp_timer_get_time();
    while(*s){
        int len=tag(s);
        if(len){v=s[len==4?2:4]-'0';s+=len;continue;}
        if((s[0]=='['&&s[1]>='0'&&s[1]<='9')||!strncmp(s,"【0",4))return ESP_ERR_INVALID_ARG;
        const char *end=s;
        while(*end && !tag(end)){
            if((*end=='['&&end[1]>='0'&&end[1]<='9')||!strncmp(end,"【0",4))return ESP_ERR_INVALID_ARG;
            ++end;
        }
        while(s<end){
            /* A control, like leading whitespace, has no sound of its own.
             * State continues through voice changes but not into the next call. */
            while(s<end){
                if(*s==' '||*s=='\r'||*s=='\n'||*s=='\t'){++s;continue;}
                /* A reading mode may be followed by a control and a
                 * speaker switch without any text between them. */
                if(end-s>=5 && s[0]=='[' && s[1]=='*'){
                    if(!memcmp(s,"[*us]",5)){lang=2;s+=5;continue;}
                    if(!memcmp(s,"[*zh]",5)){lang=1;s+=5;continue;}
                }
                unsigned k=s64_parse_control(s,(size_t)(end-s),&active);
                if(!k)break;
                s+=k;
            }
            if(s==end)break;
            size_t used=0;
            esp_err_t e=encode_part(c,s,(size_t)(end-s),lang,&active,&used);
            if(e!=ESP_OK)return e;
#ifdef LT_MINI_HOT
            if(c->cached_voice!=v){
                memcpy(&c->engine.adapter,mini_voices+v-1,sizeof(LtSpeaker));
                c->cached_voice=v;
            }
            c->engine.speaker=&c->engine.adapter;
#else
            c->engine.speaker=mini_voices+v-1;
#endif
#ifdef LTVOX_MINI_RESIDUAL03
            c->engine.residual03=v==3;
#endif
            int rc=s64_synth(&c->engine,speed,emit,c);
            if(rc)return c->status?c->status:ESP_FAIL;
            for(size_t j=0;j+5<=used;j++){
                if(s[j]!='['||s[j+1]!='*')continue;
                if(!memcmp(s+j,"[*us]",5))lang=2;
                if(!memcmp(s+j,"[*zh]",5))lang=1;
            }
            spoken=true;s+=used;
        }
    }
    return spoken?ESP_OK:ESP_ERR_INVALID_ARG;
}
esp_err_t ltvox_mini_say(const char *s,unsigned v,uint32_t speed,ltvox_mini_output_t sink,void *user){
    if(!s||!*s||v<1||v>3||!sink||speed<32768||speed>131072)return ESP_ERR_INVALID_ARG;
    if(atomic_flag_test_and_set(&busy))return ESP_ERR_INVALID_STATE;
    esp_err_t e=ESP_ERR_INVALID_STATE;
    if(ctx){
        ctx->sink=sink;ctx->user=user;ctx->status=ESP_OK;
        e=run(ctx,s,v,speed);
    }
    atomic_flag_clear(&busy);return e;
}
