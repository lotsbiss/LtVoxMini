#include <inttypes.h>
#include <stdio.h>
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "ltvox_mini.h"

typedef struct {
    size_t samples;
    uint32_t crc;
} sink_t;

static esp_err_t on_pcm(void *user, const int16_t *pcm, size_t samples)
{
    sink_t *sink = user;
    // In your application, pass the samples to the audio sink here.
    sink->crc = esp_rom_crc32_le(sink->crc, (const uint8_t *)pcm, samples * sizeof(*pcm));
    sink->samples += samples;
    return ESP_OK;
}

void app_main(void)
{
    sink_t sink = {0};
    ESP_ERROR_CHECK(ltvox_mini_init(NULL));
    const int64_t start = esp_timer_get_time();
    esp_err_t err = ltvox_mini_say("你好，Hello.", on_pcm, &sink);
    const int64_t us = esp_timer_get_time() - start;
    ESP_ERROR_CHECK(ltvox_mini_deinit());
    ESP_ERROR_CHECK(err);
    printf("LtVoxMini S3 [02] %d Hz mono PCM16, %zu samples, CRC32=%08" PRIx32 "\n",
           LTVOX_MINI_SAMPLE_RATE, sink.samples, sink.crc);
#if defined(LTVOX_MINI_MIDPOINT)
    const uint32_t expected_crc = 0x3b15aafcu;
#else
    const uint32_t expected_crc = 0x7f653718u;
#endif
    if (sink.samples == 26880 && sink.crc == expected_crc) {
        printf("synthesis_us=%" PRId64 " audio_us=%" PRIu64 "\n",
               us, (uint64_t)sink.samples * 1000000 / LTVOX_MINI_SAMPLE_RATE);
        puts("MINI EXAMPLE PASS");
    } else {
        puts("MINI EXAMPLE FAIL");
    }
}
