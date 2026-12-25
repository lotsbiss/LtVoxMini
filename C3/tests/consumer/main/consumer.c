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
void app_main(void){
    setvbuf(stdout,NULL,_IONBF,0);
    printf("LtVoxMini selftest %s\n",ltvox_mini_version());
    CHECK(ltvox_mini_deinit()==ESP_ERR_INVALID_STATE);
    CHECK(ltvox_mini_say(prompt,1,65536,capture,NULL)==ESP_ERR_INVALID_STATE);
    uint32_t expected=0;
    size_t delta=0;
    for(int pass=0;pass<3;pass++){
        size_t before=free_bytes();
        CHECK(ltvox_mini_init()==ESP_OK);
        delta=before-free_bytes();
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
    printf("SELFTEST PASS cycles=3 heap_delta=%u leak=0 crc32=%08lx\n",(unsigned)delta,(unsigned long)expected);
    puts("READY");
}
