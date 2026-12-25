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

// Exercise the component wrapper, not a parser in the test harness.
static void check_controls()
{
    auto render = [](const char *text, unsigned speed = 100) {
        Sink s;
        ESP_ERROR_CHECK(ltvox_mini_say_voice(text, 2, (65536u * speed + 50) / 100, consume, &s));
        CHECK(s.count > 0);
        return s;
    };
    auto same = [&](const char *base, const char *tagged, unsigned speed = 100) {
        const auto a = render(base, speed);
        const auto b = render(tagged, speed);
        if (a.count != b.count || a.crc != b.crc) std::printf("Control mismatch: %s\n", tagged);
        CHECK(a.count == b.count && a.crc == b.crc);
    };
    same("你好，Hello.", "你好，[s15][t5][p5]Hello.");
    same("重庆银行，行吗？", "重[t5]庆银[p5]行[s15]，行吗？");
    same("Good morning.", "Good mor[s15]ning.");
    same("[03]左边是13800138000。", "[03]左边是1380[t5]0138000。");
    same("温度12.5度。", "温度12[p5].5度。");
    same("你好。", "你[s0][s15][t10][t5][p0][p5]好。");
    same("[03]左右。", "[t9][s0][p0]【03】[r]左右。", 110);
    same("[01][t8]早！[03][t8]你好。", "[01][t8]早！【03】你好。");
    same("[02][*us][s20]AMD 7", "[*us][s20][02]AMD 7");
    same("读[s30][*py=chong2]重庆", "读[*py=chong2][s30]重庆");
    same("数[s30][*cn]123元", "数[*cn][s30]123元");

    same("频率[s30] GHz。", "频率 [s30]GHz。");
    CHECK(render("频率 [s30]GHz。").count < render("频率 GHz。").count);

    const auto plain = render("今天天气不错。");
    const auto low = render("今天[t0]天气不错。");
    const auto high = render("今天[t10]天气不错。");
    CHECK(low.count == plain.count && high.count == plain.count);
    CHECK(low.crc != plain.crc && high.crc != plain.crc && low.crc != high.crc);
    CHECK(render("今天[s0]天气不错。").count > plain.count);
    CHECK(render("今天[s30]天气不错。").count < plain.count);
    const size_t normal = render("听，听。").count;
    CHECK(render("听[p0]，听。").count < normal);
    CHECK(render("听[p10]，听。").count > normal);
    // Q16 rounding takes the existing ten-frame pause to sixteen frames.
    CHECK(render("听[p7]，听。").count == normal + 6 * LTVOX_MINI_FRAME_SAMPLES);
    CHECK(render("你好，[s31]今天。").crc != render("你好，今天。").crc);
    Sink cancelled;
    CHECK(ltvox_mini_say("[s15][t5][p5][r]", consume, &cancelled) == ESP_ERR_INVALID_ARG);
    cancelled.stop = true;
    CHECK(ltvox_mini_say("今[t9]天天气好。", consume, &cancelled) == ESP_ERR_TIMEOUT);
    CHECK(cancelled.count == LTVOX_MINI_FRAME_SAMPLES);
    CHECK(render("今天天气不错。").crc == plain.crc);
    std::puts("S3 inline controls PASS");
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
    check_controls();
    char large[606];
    for (unsigned i = 0; i < 600; i += 3) std::memcpy(large + i, "好", 3);
    large[600] = 0;
    Sink longer;
    ESP_ERROR_CHECK(ltvox_mini_say(large, consume, &longer));
    CHECK(longer.count > 0);
    // The inline marker must not change how the overlong Han run is split.
    std::memmove(large + 305, large + 300, 301);
    std::memcpy(large + 300, "[s15]", 5);
    Sink chunked;
    ESP_ERROR_CHECK(ltvox_mini_say(large, consume, &chunked));
    CHECK(chunked.count == longer.count && chunked.crc == longer.crc);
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
