#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <inttypes.h>
#include "ltvox_mini.h"
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "esp_rom_serial_output.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "audio.h"

enum { MAX_TEXT=4096, RING_SAMPLES=256*64 };
static unsigned speaker=1, speed=100;
static char line[MAX_TEXT+1];
static const char demo[]="[01]Good morning,早上好。[02]今天重庆多云。[03]我是你的AI助理。";
typedef struct {
    int64_t t0,first;
    uint32_t crc,samples,lead;
    bool play;
} Job;
static Job job;
static int16_t *ring;
static char pending[256];
static size_t used;
static bool cancel,overflow,complete;
static int getbyte(void){
    uint8_t c;
    return esp_rom_output_rx_one_char(&c)==0?(int)c:-1;
}
void mini_console_poll(void){
    if(complete)return;
    int c;
    while((c=getbyte())>=0){
        if(c=='\n'||c=='\r'){
            if(!used&&!overflow)continue;
            pending[used]=0;
            if(!overflow&&!strcmp(pending,"/stop")){cancel=true;used=0;}
            else complete=true;
            return;
        }
        if(!c||used>=sizeof(pending)-1)overflow=true;
        else pending[used++]=(char)c;
    }
}
static esp_err_t on_pcm(void *arg,const int16_t *pcm,size_t n){
    Job *j=arg;
    int64_t now=esp_timer_get_time();
    if(!j->samples)j->first=now-j->t0;
    mini_console_poll();
    if(cancel)return ESP_ERR_NOT_FINISHED;
    j->crc=esp_rom_crc32_le(j->crc,(const uint8_t*)pcm,n*2);
    j->samples+=n;
    if(!j->play)return ESP_OK;
    if(j->samples==6*256){
        // Keep enough PCM for the next voice's frontend and lookahead.
        uint32_t lead=(uint32_t)(j->first*3/2+48000);
        if(lead<106667)lead=106667;
        if(lead>405333)lead=405333;
        uint32_t samples=((lead*24u/1000+255)/256)*256;
        if(audio_stream_raise_prefill(samples))j->lead=samples;
    }
    return audio_stream_push(pcm,n);
}
static void run(const char *s,bool play){
    audio_stream_stats_t st={0};
    if(play){
        if(!ring){
            ring=heap_caps_malloc(RING_SAMPLES*2,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
            if(!ring){puts("ERR no ring memory");return;}
            audio_init();
        }
        if(audio_stream_begin(ring,RING_SAMPLES,2560)!=ESP_OK){puts("ERR PDM begin");return;}
    }
    cancel=false;
    job=(Job){.play=play,.lead=2560};
    job.t0=esp_timer_get_time();
    esp_err_t rc=ltvox_mini_say(s,speaker,(speed*65536u+50)/100,on_pcm,&job);
    int64_t ready=esp_timer_get_time()-job.t0;
    if(play){
        if(rc==ESP_OK)rc=audio_stream_end(&st);
        else audio_stream_abort();
    }
    if(rc!=ESP_OK||!job.samples){printf("ERR %s samples=%lu\n",cancel?"stopped":esp_err_to_name(rc),(unsigned long)job.samples);return;}
    int64_t us=ready-st.wait_us;
    printf("PCM samples=%lu crc32=%08lx first_us=%lld synth_us=%lld rtf_x10000=%lld stack=%u heap=%lu low=%lu\n",
        (unsigned long)job.samples,(unsigned long)job.crc,(long long)job.first,(long long)us,
        (long long)((us*240+job.samples/2)/job.samples),(unsigned)uxTaskGetStackHighWaterMark(NULL),
        (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    if(play)printf("PLAY ESP_OK samples=%lu start_us=%lld elapsed_us=%lld wait_us=%lld lead=%lu min=%lu underrun=%lu\n",
        (unsigned long)st.played,(long long)(st.started_us-job.t0),(long long)st.elapsed_us,
        (long long)st.wait_us,(unsigned long)job.lead,(unsigned long)st.min_queued,(unsigned long)st.underrun_samples);
}
static bool pull(unsigned n){
    if(!n||n>MAX_TEXT)return false;
    unsigned i=0;
    while(i<n){
        unsigned k=n-i>96?96:n-i;
        printf("PULL %u\n",k);fflush(stdout);
        int64_t deadline=esp_timer_get_time()+5000000;
        while(k){
            int c=getbyte();
            if(c<0){if(esp_timer_get_time()>deadline)return false;vTaskDelay(1);continue;}
            if(!c)return false;
            line[i++]=(char)c;k--;
        }
    }
    line[i]=0;return true;
}
static void command(void){
    if(!strcmp(line,"/bench"))run(demo,false);
    else if(!strcmp(line,"/demo"))run(demo,true);
    else if(!strncmp(line,"/speed ",7)){
        char *end;
        unsigned long n=strtoul(line+7,&end,10);
        if(*end||n<50||n>200)puts("ERR speed 50..200");
        else {speed=(unsigned)n;printf("SPEED %u\n",speed);}
    }else if(!strncmp(line,"/read ",6)||!strncmp(line,"/test ",6)){
        bool play=line[1]=='r';char *end;
        unsigned long n=strtoul(line+6,&end,10);
        if(*end||!pull(n))puts("ERR payload");
        else run(line,play);
    }else if(line[0]=='/')puts("ERR command");
    else if(strlen(line)==4&&line[0]=='['&&line[1]=='0'&&line[2]>='1'&&line[2]<='3'&&line[3]==']'){
        speaker=line[2]-'0'; printf("VOICE %02u\n",speaker);
    }else run(line,true);
}
void app_main(void){
    setvbuf(stdout,NULL,_IONBF,0);
    ESP_ERROR_CHECK(ltvox_mini_init());
    printf("LtVoxMini C3 %s 24000 Hz context=%u phase=%u heap=%lu\n",ltvox_mini_version(),(unsigned)ltvox_mini_context_size(),(unsigned)ltvox_mini_phase_size(),
        (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    for(;;){
        printf("READY /bench /demo /read N /test N /speed 50..200 [01][02][03] voice=%02u speed=%u\n",speaker,speed);
        size_t n=used;bool bad=overflow,done=complete;
        memcpy(line,pending,n);used=0;complete=false;overflow=false;
        while(!done){
            int c=getbyte();
            if(c<0){vTaskDelay(1);continue;}
            if(c=='\n'||c=='\r'){
                if(c=='\r'&&n>=6&&(!memcmp(line,"/test ",6)||!memcmp(line,"/read ",6)))continue;
                if(n||bad)break;
            }else if(!c||n==MAX_TEXT)bad=true;
            else line[n++]=(char)c;
        }
        line[n]=0;
        if(bad)puts("ERR invalid/long line");
        else command();
    }
}
