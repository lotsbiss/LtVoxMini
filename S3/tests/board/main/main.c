// ESP32-S3 wall time, CPU0 only. PCM goes to a CRC sink without playback or UART traffic.
#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "esp_psram.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ltvox_mini.h"
#include "corpus.h"

#if !CONFIG_FREERTOS_UNICORE || !CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ_240
#error "Board benchmark requires CPU0 only at 240 MHz"
#endif

typedef struct {
    uint32_t samples, crc;
    int64_t start, first;
    unsigned stack;
} sink_t;

static esp_err_t consume(void *arg, const int16_t *pcm, size_t n)
{
    sink_t *s = arg;
    if (xPortGetCoreID() != 0 || n != LTVOX_MINI_FRAME_SAMPLES) return ESP_FAIL;
    if (!s->samples) {
        s->first = esp_timer_get_time() - s->start;
        s->stack = uxTaskGetStackHighWaterMark(NULL);
    }
    s->crc = esp_rom_crc32_le(s->crc, (const uint8_t *)pcm, n * sizeof(*pcm));
    s->samples += n;
    return ESP_OK;
}

static void measure(int ram, unsigned voice, unsigned i, int warm)
{
    sink_t s = {0};
    s.start = esp_timer_get_time();
    esp_err_t rc = ltvox_mini_say_voice(corpus[i], voice, LTVOX_MINI_SPEED_NORMAL, consume, &s);
    int64_t elapsed = esp_timer_get_time() - s.start;
    ESP_ERROR_CHECK(rc);
    if (!s.samples) abort();
    printf("%s ram=%d voice=%02u id=%u samples=%" PRIu32 " crc=%08" PRIx32
           " us=%" PRId64 " first=%" PRId64 " stack=%u\n", warm ? "WARM" : "CASE",
           ram, voice, i, s.samples, s.crc, elapsed, s.first, s.stack);
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(12));
}

void app_main(void)
{
    const unsigned voices[] = {2, 1, 3};
    printf("BENCH model=FAST cores=%d mhz=%d psram=%u rate=%d\n",
           (int)portNUM_PROCESSORS,CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
           (unsigned)esp_psram_get_size(), LTVOX_MINI_SAMPLE_RATE);
    for (int ram = 0; ram < 2; ++ram) {
        ltvox_mini_config_t cfg = {.use_psram = ram};
        const unsigned in = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
        size_t initial = heap_caps_get_free_size(in);
        size_t ext = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        int64_t start = esp_timer_get_time();
        ESP_ERROR_CHECK(ltvox_mini_init(&cfg));
        int64_t init = esp_timer_get_time() - start;
        printf("MEM ram=%d internal=%zu external=%zu init_us=%" PRId64 "\n", ram,
               initial-heap_caps_get_free_size(in), ext-heap_caps_get_free_size(MALLOC_CAP_SPIRAM), init);
        for (unsigned v = 0; v < sizeof(voices)/sizeof(*voices); ++v) {
            measure(ram, voices[v], 0, 1);
            for (unsigned i = 0; i < sizeof(corpus)/sizeof(*corpus); ++i)
                measure(ram, voices[v], i, 0);
        }
        ESP_ERROR_CHECK(ltvox_mini_deinit());
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    puts("BOARD PASS");
}
