#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ltvox_mini.h"
#include "fixtures.h"

#define CHECK(expr) do { if (!(expr)) { \
    std::printf("MINI TEST FAIL line %d: %s\n", __LINE__, #expr); \
    std::abort(); \
} } while (0)

struct Sink {
    size_t count = 0;
    uint32_t crc = 0;
    size_t min_stack = SIZE_MAX;
    bool stop = false;
};

static esp_err_t consume(void *arg, const int16_t *pcm, size_t n)
{
    auto &sink = *static_cast<Sink *>(arg);
    CHECK(pcm && n == LTVOX_MINI_FRAME_SAMPLES && xPortGetCoreID() == 0);
    // Avoid scanning the worker stack on every single 256-sample frame.
    if (!sink.count) sink.min_stack = uxTaskGetStackHighWaterMark(nullptr);
    sink.crc = esp_rom_crc32_le(sink.crc, reinterpret_cast<const uint8_t *>(pcm), n * sizeof(*pcm));
    sink.count += n;
    if (sink.stop) {
        CHECK(ltvox_mini_say("好。", consume, arg) == ESP_ERR_INVALID_STATE);
        CHECK(ltvox_mini_deinit() == ESP_ERR_INVALID_STATE);
        return ESP_ERR_TIMEOUT;
    }
    return ESP_OK;
}

static size_t check_fixture(const Fixture &f, unsigned i, int64_t &total_us)
{
    Sink sink;
    const int64_t start = esp_timer_get_time();
    ESP_ERROR_CHECK(ltvox_mini_say(f.text, consume, &sink));
    total_us += esp_timer_get_time() - start;
    std::printf("case %u samples=%zu crc=%08" PRIx32 " stack_free=%zu\n",
                i, sink.count, sink.crc, sink.min_stack);
    CHECK(sink.count == f.count && sink.crc == f.crc);
    return sink.min_stack;
}

extern "C" void app_main()
{
    Sink sink;
    CHECK(ltvox_mini_say("好。", consume, &sink) == ESP_ERR_INVALID_STATE);
    CHECK(ltvox_mini_deinit() == ESP_ERR_INVALID_STATE);
    ltvox_mini_config_t cfg = {};
    cfg.use_psram = true;
#if !CONFIG_SPIRAM
    CHECK(ltvox_mini_init(&cfg) == ESP_ERR_NO_MEM);
    cfg.use_psram = false;
#endif
    auto free_ram = [] { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); };
    const size_t external_before = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    size_t before = free_ram();
    ESP_ERROR_CHECK(ltvox_mini_init(&cfg));
    const size_t used = before - free_ram();
    const size_t external = external_before - heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    CHECK(cfg.use_psram ? external > 0 : external == 0);
    std::printf("worker_external=%zu\n", external);
    CHECK(ltvox_mini_init(nullptr) == ESP_ERR_INVALID_STATE);
    CHECK(ltvox_mini_say(nullptr, consume, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say("", consume, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say("好。", nullptr, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say("\xE4\xB8", consume, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say_at_speed("好。", 32767, consume, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say_at_speed("好。", 131073, consume, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say_voice("好。", 0, 65536, consume, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say_voice("好。", 4, 65536, consume, &sink) == ESP_ERR_INVALID_ARG);
    CHECK(ltvox_mini_say("[01]", consume, &sink) == ESP_ERR_INVALID_ARG);
#ifdef LTVOX_MINI_RESIDUAL03
    constexpr unsigned speed03[] = {65536, 72090, 65536};
    for (unsigned i = 0; i < 3; ++i) {
        Sink end;
        ESP_ERROR_CHECK(ltvox_mini_say_voice(endings[i].text, 3, speed03[i], consume, &end));
        CHECK(end.count == endings[i].count && end.crc == endings[i].crc);
    }
#endif
    for (unsigned v = 1; v <= 3; ++v) {
        Sink check;
        const auto &target = speakers[v-1];
        ESP_ERROR_CHECK(ltvox_mini_say_voice(target.text, v, 65536, consume, &check));
        CHECK(check.count == target.count && check.crc == target.crc);
    }
    Sink tags, sequential;
    ESP_ERROR_CHECK(ltvox_mini_say("[01]好。【02】好。[03]好。", consume, &tags));
    for (unsigned v = 1; v <= 3; ++v)
        ESP_ERROR_CHECK(ltvox_mini_say_voice("好。", v, 65536, consume, &sequential));
    CHECK(tags.count == sequential.count && tags.crc == sequential.crc);
    // The same phonemes must follow each voice change, even on a second
    // visit to voice 03 and on the transition back to voice 01.
    const unsigned order[] = {1, 3, 2, 3, 1};
    Sink switched, isolated;
    ESP_ERROR_CHECK(ltvox_mini_say("[01]左右。[03]左右。【02】左右。[03]左右。[01]左右。", consume, &switched));
    for (unsigned v : order)
        ESP_ERROR_CHECK(ltvox_mini_say_voice("左右。", v, 65536, consume, &isolated));
    CHECK(switched.count > 0 && switched.count == isolated.count && switched.crc == isolated.crc);
    char large[601];
    for (unsigned i = 0; i < 600; i += 3) std::memcpy(large + i, "好", 3);
    large[600] = 0;
    Sink longer;
    ESP_ERROR_CHECK(ltvox_mini_say(large, consume, &longer));
    CHECK(longer.count > 0);
    char unbroken[201];
    std::memset(unbroken, 'b', 200);
    unbroken[200] = 0;
    CHECK(ltvox_mini_say(unbroken, consume, &sink) == ESP_ERR_INVALID_SIZE);
    CHECK(sink.count == 0);
    sink.stop = true;
    CHECK(ltvox_mini_say("好。", consume, &sink) == ESP_ERR_TIMEOUT);
    CHECK(sink.count == LTVOX_MINI_FRAME_SAMPLES);

    size_t lowest = SIZE_MAX, samples = 0;
    int64_t total_us = 0;
    for (unsigned i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); ++i) {
        size_t left = check_fixture(fixtures[i], i, total_us);
        samples += fixtures[i].count;
        if (left < lowest) lowest = left;
    }
    std::printf("reference_synthesis_us=%" PRId64 " audio_us=%" PRIu64 "\n",
                total_us, static_cast<uint64_t>(samples) * 1000000 / LTVOX_MINI_SAMPLE_RATE);
    Sink slow, fast;
    ESP_ERROR_CHECK(ltvox_mini_say_at_speed(fixtures[0].text, 32768, consume, &slow));
    ESP_ERROR_CHECK(ltvox_mini_say_at_speed(fixtures[0].text, 131072, consume, &fast));
    CHECK(slow.count == 54272 && slow.crc == slow_crc);
    CHECK(fast.count == 13312 && fast.crc == fast_crc);
    std::printf("speed_extremes slow=%zu/%08" PRIx32 " fast=%zu/%08" PRIx32 "\n",
                slow.count, slow.crc, fast.count, fast.crc);
    ESP_ERROR_CHECK(ltvox_mini_deinit());
    vTaskDelay(2);
    cfg.use_caller_task = true;
    before = free_ram();
    ESP_ERROR_CHECK(ltvox_mini_init(&cfg));
    const size_t direct = before - free_ram();
    check_fixture(fixtures[0], 0, total_us);
    ESP_ERROR_CHECK(ltvox_mini_deinit());
    std::printf("worker_internal=%zu direct_internal=%zu worker_stack_free=%zu\n", used, direct, lowest);
    std::puts("MINI TEST PASS");
}
