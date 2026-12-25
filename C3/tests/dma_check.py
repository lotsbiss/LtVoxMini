"""Exercise the firmware queue on a host with a virtual cyclic three-descriptor DMA.
Feed sequence numbers, never synthesized or recorded audio. Use a VS x64 developer prompt.
"""
import argparse,json,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parents[1]
ap=argparse.ArgumentParser()
ap.add_argument('--traces',type=Path,help='Optional traces.json from the consumer QEMU test')
args=ap.parse_args()
with tempfile.TemporaryDirectory() as temp:
    d=Path(temp)
    header=(root/'main/audio.h').read_text('utf8').replace('#include "esp_err.h"','typedef int esp_err_t;')
    code=(root/'main/audio.c').read_text('utf8')
    code=code[code.index('extern void mini_console_poll'):]
    code=code[:code.index('void audio_init(void)')]+code[code.index('static bool valid_buffer'):]
    code=code.replace('__asm__ volatile ("" ::: "memory")','((void)0)')
    stubs=r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdbool.h>
#define IRAM_ATTR
#define CONFIG_IDF_TARGET_ESP32C3 1
#define CONFIG_FREERTOS_UNICORE 1
enum { ESP_OK=0, ESP_ERR_INVALID_STATE=1, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_SIZE, ESP_ERR_TIMEOUT, ESP_FAIL };
typedef void *i2s_chan_handle_t;
typedef struct {int16_t *dma_buf;size_t size;} i2s_event_data_t;
static int64_t now=200,deadline; // Unit = 1/10 us
static int di,slot,enabled,stall;
static int16_t fifo[3][128],sink[2000000];
static unsigned total;
int64_t esp_timer_get_time(void){return now/10;}
int esp_ptr_in_dram(const void *buf){return buf!=NULL;}
void vTaskDelay(int ticks);
void mini_console_poll(void){}
int i2s_channel_preload_data(void*h,const void *x,size_t n,size_t *count){
    assert(di<3&&n==256);memcpy(fifo[di++],x,n);*count=n;return 0;
}
int i2s_channel_enable(void*h){assert(di==3);slot=0;enabled=1;deadline=now+53248;return 0;}
int i2s_channel_disable(void*h){enabled=0;di=0;return 0;}
'''
    fixture=r'''
static void advance(int us){
    int64_t end=now+10*us;
    while(enabled&&!stall&&deadline<=end){
        now=deadline;deadline+=53248;
        int16_t *f=fifo[slot];
        i2s_event_data_t e={f,256};
        if(feeding&&!stream.priming&&!stream.drain_left&&!stream.done){
            size_t take=stream.valid[stream.slot];assert(total+take<=2000000);
            memcpy(sink+total,f,2*take);total+=(unsigned)take;
        }
        memset(f,0,256);on_sent(tx,&e,NULL);slot=(slot+1)%3;
    }
    now=end;
}
void vTaskDelay(int n){advance(n*1000);}
static int16_t ring[16384],seq[2000000];
static void play(unsigned n,int interval,int heavy){
    total=0;
    assert(!audio_stream_begin(ring,16384,2560));
    for(unsigned i=0;i<n;){
        unsigned k=n-i<256?n-i:256;
        if(i==1280&&heavy)assert(audio_stream_raise_prefill(5632));
        advance(interval);
        if(heavy&&i==8192)advance(125000);
        assert(!audio_stream_push(seq+i,k));i+=k;
    }
    audio_stream_stats_t stats={0};
    assert(!audio_stream_end(&stats));
    assert(stats.underrun_samples==0&&stats.played==n&&total==n);
    for(unsigned i=0;i<n;i++){
        int edge=(int)(i<n-i-1?i:n-i-1);
        assert(sink[i]==(edge<120?seq[i]*edge/120:seq[i]));
    }
    advance(32000);for(int i=0;i<3;i++)for(int j=0;j<128;j++)assert(fifo[i][j]==0);
}
static void replay(FILE *fp){
    char name[64];
    unsigned target,count;
    while(fscanf(fp,"%63s%u%u",name,&target,&count)==3){
        assert(count>6&&count*256<=2000000);
        for(unsigned warm=0;warm<=1;warm++){
            if(!warm){
                if(carrier_on){
                    assert(!i2s_channel_disable(tx));
                    carrier_on=false;
                }
            }
            long offset=ftell(fp);
            total=0;
            assert(!audio_stream_begin(ring,16384,2560));
            int64_t init=esp_timer_get_time();
            unsigned first=0,lead_samples=2560;
            for(unsigned j=0;j<count;j++){
                unsigned dt;
                assert(fscanf(fp,"%u",&dt)==1);
                if(!j)first=dt;
                advance(dt);
                if(j==5){
                    /* Insert the actual prefill rule from the example. */
                    POLICY
                }
                assert(!audio_stream_push(seq+j*256,256));
            }
            audio_stream_stats_t st={0};
            assert(!audio_stream_end(&st));
            printf("%s %u %s first=%u start=%lld lead=%u min=%u underrun=%u\n",
                   name,target,warm?"warm":"cold",first,(long long)(st.started_us-init),
                   lead_samples,st.min_queued,st.underrun_samples);
            assert(st.played==count*256&&total==st.played);
            for(unsigned i=0;i<total;i++){
                int edge=(int)(i<total-i-1?i:total-i-1);
                assert(sink[i]==(edge<120?seq[i]*edge/120:seq[i]));
            }
            assert(st.underrun_samples==0);
            advance(32000);
            if(!warm)assert(fseek(fp,offset,SEEK_SET)==0);
        }
    }
}
int main(int argc,char **argv){
    tx=(void*)1;
    for(int i=0;i<2000000;i++)seq[i]=(int16_t)(i%28657-14280);
    if(argc>1){
        FILE *fp=fopen(argv[1],"rb");assert(fp);
        replay(fp);fclose(fp);
        puts("PASS measured callback intervals rescaled to target RTF");
        return 0;
    }
    play(256,6000,0);play(1024,4100,0);play(98209,1500,0);
    play(98209,9600,1);play(54016,5000,0);
    assert(!audio_stream_begin(ring,16384,2560));
    total=0;assert(!audio_stream_push(seq,3072));advance(270000);
    audio_stream_stats_t st={0};assert(!audio_stream_end(&st));assert(st.underrun_samples>0);
    assert(!audio_stream_begin(ring,16384,2560));assert(!audio_stream_push(seq,5120));
    advance(31500);audio_stream_abort();advance(30000);
    play(12800,1000,0);
    stall=1;assert(!audio_stream_begin(ring,16384,2560));assert(!audio_stream_push(seq,2560));
    assert(audio_stream_end(&st)==ESP_ERR_TIMEOUT);stall=0;
    play(333,5000,0);
    puts("PASS cold/warm, wraps, partial tail, 125 ms stalls, idle, underrun, abort and DMA timeout recovery");
}
'''
    main=(root/'main/main.c').read_text('utf8')
    policy=main[main.index('uint32_t lead='):main.index('\n    }',main.index('uint32_t lead='))]
    policy=policy.replace('j->first','first').replace('j->lead','lead_samples')
    fixture=fixture.replace('POLICY',policy)
    (d/'test.c').write_text(stubs+header+'\n'+code+'\n'+fixture,encoding='utf8')
    subprocess.run(['cl','/nologo','/D_CRT_SECURE_NO_WARNINGS','/std:c11','/utf-8','/O2','test.c'],check=True,cwd=d)
    run=[d/'test.exe']
    if args.traces:
        traces=json.loads(args.traces.read_text('utf8'))
        assert len(traces)==6
        with (d/'trace.txt').open('w',encoding='ascii') as fp:
            # 128 PCM samples per 5324.8 us DMA descriptor. Scale virtual
            # callback spacing to fixed RTF scenarios, not board estimates.
            for name,entry in traces.items():
                deltas=entry['delta_us']
                for percent in (35,50,80,90):
                    scale=len(deltas)*10649.6*percent/(100*sum(deltas))
                    print(name,percent,len(deltas),*(round(x*scale) for x in deltas),file=fp)
        run.append('trace.txt')
    subprocess.run(run,check=True,cwd=d,timeout=30)
