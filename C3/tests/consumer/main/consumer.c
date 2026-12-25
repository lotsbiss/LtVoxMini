/* Standalone component acceptance test. No audio peripheral is initialized. */
#include "ltvox_mini.h"
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char dialogue[] asm("_binary_dialogue_txt_start");
extern const char weather[] asm("_binary_weather_txt_start");
#define CHECK(test) do { if(!(test)){printf("SELFTEST FAILED line=%d\n",__LINE__);abort();} } while(0)
static uint16_t elapsed[7500];
static uint32_t frames,crc;
static int64_t previous;
static const char prompt[]="[01]Good morning,早上好。[02]今天重庆多云。[03]我是你的AI助理。";

static esp_err_t capture(void *arg,const int16_t *pcm,size_t n){
    int64_t now=esp_timer_get_time();
    CHECK(n==LTVOX_MINI_FRAME_SAMPLES && frames<sizeof(elapsed)/sizeof(elapsed[0]));
    CHECK(now>=previous && now-previous<=UINT16_MAX);
    elapsed[frames++]=(uint16_t)(now-previous);
    previous=now;
    crc=esp_rom_crc32_le(crc,(const uint8_t*)pcm,n*2);
    return ESP_OK;
}
static esp_err_t cancel(void *arg,const int16_t *pcm,size_t n){
    if(!frames){
        CHECK(ltvox_mini_deinit()==ESP_ERR_INVALID_STATE);
        CHECK(ltvox_mini_say(prompt,2,65536,capture,NULL)==ESP_ERR_INVALID_STATE);
    }
    return ++frames==7?ESP_ERR_NOT_FINISHED:ESP_OK;
}
static size_t free_bytes(void){
    return heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
}
static uint32_t speech(const char *name,const char *s,unsigned speed){
    frames=crc=0;
    previous=esp_timer_get_time();
    CHECK(ltvox_mini_say(s,1,(65536u*speed+50)/100,capture,NULL)==ESP_OK);
    CHECK(crc && frames>0);
    if(name){
        printf("TRACE %s %u %u %08lx ",name,speed,(unsigned)frames,(unsigned long)crc);
        for(unsigned j=0;j<frames;j++)printf("%04x",(unsigned)elapsed[j]);
        putchar('\n');
    }
    return crc;
}
/* Compare whole requests through the public API, including automatic splits.
 * Do not use host or S3 PCM as a reference for the C3 implementation. */
static uint32_t inline_pcm(const char *text,unsigned speed,unsigned *count){
    frames=crc=0;
    previous=esp_timer_get_time();
    CHECK(ltvox_mini_say(text,2,(65536u*speed+50)/100,capture,NULL)==ESP_OK);
    CHECK(frames>0);
    if(count)*count=frames;
    return crc;
}
static void same_pcm(const char *base,const char *tagged,unsigned speed){
    unsigned n,m;
    uint32_t a=inline_pcm(base,speed,&n);
    uint32_t b=inline_pcm(tagged,speed,&m);
    if(n!=m||a!=b)printf("Control mismatch: %s\n",tagged);
    CHECK(n==m&&a==b);
}
static void check_controls(void){
    same_pcm("你好，Hello.","你好，[s15][t5][p5]Hello.",100);
    same_pcm("重庆银行，行吗？","重[t5]庆银[p5]行[s15]，行吗？",100);
    same_pcm("Good morning.","Good mor[s15]ning.",100);
    same_pcm("[03]左边是13800138000。","[03]左边是1380[t5]0138000。",100);
    same_pcm("温度12.5度。","温度12[p5].5度。",100);
    same_pcm("你好。","你[s0][s15][t10][t5][p0][p5]好。",100);
    same_pcm("[03]左右。","[t9][s0][p0]【03】[r]左右。",110);
    same_pcm("[01][t8]早！[03][t8]你好。","[01][t8]早！【03】你好。",100);
    same_pcm("[02][*us][s20]AMD 7","[*us][s20][02]AMD 7",100);
    same_pcm("读[s30][*py=chong2]重庆","读[*py=chong2][s30]重庆",100);
    same_pcm("数[s30][*cn]123元","数[*cn][s30]123元",100);

    same_pcm("频率[s30] GHz。","频率 [s30]GHz。",100);
    uint32_t fast_unit=inline_pcm("频率 [s30]GHz。",100,NULL);
    CHECK(fast_unit!=inline_pcm("频率 GHz。",100,NULL));

    unsigned normal,low,high;
    uint32_t plain=inline_pcm("今天天气不错。",100,&normal);
    uint32_t down=inline_pcm("今天[t0]天气不错。",100,&low);
    uint32_t up=inline_pcm("今天[t10]天气不错。",100,&high);
    CHECK(low==normal&&high==normal&&plain!=down&&plain!=up&&up!=down);
    inline_pcm("今天[s0]天气不错。",100,&low);
    inline_pcm("今天[s30]天气不错。",100,&high);
    CHECK(low>normal&&high<normal);
    inline_pcm("听，听。",100,&normal);
    inline_pcm("听[p0]，听。",100,&low);
    inline_pcm("听[p10]，听。",100,&high);
    CHECK(low<normal&&normal<high);
    /* Ten pause frames scaled by the nearest Q16 value for 1.65 give 16. */
    inline_pcm("听[p7]，听。",100,&high);
    CHECK(high==normal+6);
    uint32_t literal=inline_pcm("你好，[s31]今天。",100,NULL);
    CHECK(literal!=inline_pcm("你好，今天。",100,NULL));
    CHECK(ltvox_mini_say("[s15][t5][p5][r]",2,65536,capture,NULL)==ESP_ERR_INVALID_ARG);
    frames=0;
    CHECK(ltvox_mini_say("今[t9]天天气好。",2,65536,cancel,NULL)==ESP_ERR_NOT_FINISHED&&frames==7);
    CHECK(inline_pcm("今天天气不错。",100,NULL)==plain);

    /* Force a split without spending hundreds of frames reading filler. */
    char long_text[1100]="[s30]你好。";
    size_t head=strlen(long_text);
    memset(long_text+head,' ',1030-head);
    strcpy(long_text+1030,"再见。");
    same_pcm("[s30]你好。[02][s30]再见。",long_text,100);
    puts("C3 inline controls PASS");
}

void app_main(void){
    setvbuf(stdout,NULL,_IONBF,0);
    printf("LtVoxMini selftest %s\n",ltvox_mini_version());
    CHECK(ltvox_mini_deinit()==ESP_ERR_INVALID_STATE);
    CHECK(ltvox_mini_say(prompt,1,65536,capture,NULL)==ESP_ERR_INVALID_STATE);
    uint32_t expected=0;
    size_t delta=0,before=0,active=0;
    for(int pass=0;pass<3;pass++){
        before=free_bytes();
        CHECK(ltvox_mini_init()==ESP_OK);
        active=free_bytes();
        delta=before-active;
        CHECK(delta>=ltvox_mini_context_size()+ltvox_mini_phase_size());
        CHECK(ltvox_mini_init()==ESP_ERR_INVALID_STATE);
        CHECK(ltvox_mini_say(prompt,4,65536,capture,NULL)==ESP_ERR_INVALID_ARG);
        CHECK(ltvox_mini_say(prompt,1,32767,capture,NULL)==ESP_ERR_INVALID_ARG);
        CHECK(ltvox_mini_say(prompt,1,131073,capture,NULL)==ESP_ERR_INVALID_ARG);
        frames=0;
        CHECK(ltvox_mini_say(prompt,2,65536,cancel,NULL)==ESP_ERR_NOT_FINISHED && frames==7);
        /* The same text on another voice must not retain any of 03's state. */
        uint32_t before_switch=speech(NULL,"[01]左右。",100);
        uint32_t right=speech(NULL,"[03]左右。",100);
        CHECK(before_switch==speech(NULL,"[01]左右。",100));
        CHECK(right==speech(NULL,"[03]左右。",100));
        uint32_t got=speech(NULL,prompt,100);
        if(pass)CHECK(got==expected);
        expected=got;
        if(pass==2){
            check_controls();
            const unsigned speeds[]={50,100,200};
            for(int k=0;k<3;k++){
                speech("dialogue",dialogue,speeds[k]);
                speech("weather",weather,speeds[k]);
            }
        }
        CHECK(ltvox_mini_deinit()==ESP_OK);
        CHECK(free_bytes()==before);
    }
    CHECK(heap_caps_check_integrity_all(true));
    printf("SELFTEST PASS cycles=3 heap_delta=%u leak=0 crc32=%08lx "
           "free_before=%u free_active=%u free_after=%u\n",
           (unsigned)delta,(unsigned long)expected,(unsigned)before,(unsigned)active,(unsigned)free_bytes());
    puts("READY");
}
