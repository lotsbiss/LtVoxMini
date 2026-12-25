#include "ltvox_mini.h"

#include <stdatomic.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "tts.h"

extern const uint8_t ltvox_mini_blob[];
extern const uint8_t ltvox_mini_blob_end[];
extern const LtSpeaker ltvox_mini_voices[];
extern const uint8_t ltvox_mini_voices_end[];

typedef struct {
    const char *text;
    uint32_t speed;
    unsigned voice;
    ltvox_mini_output_t output;
    void *user;
    esp_err_t result;
    int64_t last_yield;
} request_t;

static atomic_flag busy = ATOMIC_FLAG_INIT;
static S64Tts *context;
S64PhaseRow *s64_phase_map;
#ifdef LTVOX_MINI_S3_OPT
static int8_t *band_ram;
const int8_t *s64_band_weights;
#endif
static TaskHandle_t worker;
static SemaphoreHandle_t start, done;
static request_t *pending;

static int emit(void *arg, const int16_t *pcm, unsigned samples)
{
    request_t *req = arg;
    req->result = req->output(req->user, pcm, samples);
    if (req->result != ESP_OK) {
        return 1;
    }
    // Give the CPU0 idle task a chance to run even with a nonblocking sink.
    if (esp_timer_get_time() - req->last_yield >= 500000) {
        vTaskDelay(1);
        req->last_yield = esp_timer_get_time();
    }
    return 0;
}

// Parse only whole voice tags. A tag never changes the next request.
static unsigned voice_tag(const char *p)
{
    if (p[0] == '[' && p[1] == '0' && p[2] >= '1' && p[2] <= '3' && p[3] == ']') return 4;
    if (!strncmp(p, "【0", 4) && p[4] >= '1' && p[4] <= '3' && !strncmp(p + 5, "】", 3)) return 8;
    return 0;
}

static int say_parts(request_t *req)
{
    const char *p = req->text;
    unsigned voice = req->voice, language = 0;
    bool spoken = false;
    while (*p) {
        unsigned tag = voice_tag(p);
        if (tag) {
            voice = p[tag == 4 ? 2 : 4] - '0';
            p += tag;
            continue;
        }
        const char *end = p;
        while (*end && !voice_tag(end)) ++end;
        while (p < end && strchr(" \t\r\n", *p)) ++p;
        // A language switch can precede a voice switch with no spoken text.
        while (end - p >= 5 && (!memcmp(p,"[*us]",5) || !memcmp(p,"[*zh]",5))) {
            language = p[2]=='u' ? 2 : 1;
            p += 5;
            while (p < end && strchr(" \t\r\n", *p)) ++p;
        }
        if (p != end) {
            context->speaker = &ltvox_mini_voices[voice - 1];
#ifdef LTVOX_MINI_MIDPOINT
            context->speaker_index = (uint8_t)(voice - 1);
#endif
#ifdef LTVOX_MINI_RESIDUAL03
            context->residual03 = voice == 3;
#endif
            int rc = s64_say_scoped(context, p, (size_t)(end - p), req->speed, emit, req, &language);
            if (rc != S64_OK) return rc;
            spoken = true;
        }
        p = end;
    }
    return spoken ? S64_OK : S64_ETEXT;
}

static esp_err_t synthesize(request_t *req)
{
    req->last_yield = esp_timer_get_time();
    int rc = say_parts(req);
    switch (rc) {
    case S64_OK:     return ESP_OK;
    case S64_ESTOP:  return req->result;
    case S64_ELIMIT: return ESP_ERR_INVALID_SIZE;
    case S64_ETEXT:
    case S64_ECHAR:
    case S64_EPHONE: return ESP_ERR_INVALID_ARG;
    case S64_EVOICE: return ESP_ERR_INVALID_CRC;
    default:         return ESP_FAIL;
    }
}

static void run_worker(void *arg)
{
    for (;;) {
        xSemaphoreTake(start, portMAX_DELAY);
        request_t *req = pending;
        req->result = synthesize(req);
        xSemaphoreGive(done);
    }
}

static void release_resources(void)
{
    if (worker) {
        vTaskDelete(worker);
        worker = NULL;
    }
    if (start) {
        vSemaphoreDelete(start);
        start = NULL;
    }
    if (done) {
        vSemaphoreDelete(done);
        done = NULL;
    }
    heap_caps_free(s64_phase_map);
    s64_phase_map = NULL;
#ifdef LTVOX_MINI_S3_OPT
    heap_caps_free(band_ram);
    band_ram = NULL;
    s64_band_weights = NULL;
#endif
    heap_caps_free(context);
    context = NULL;
}

esp_err_t ltvox_mini_init(const ltvox_mini_config_t *config)
{
    if (atomic_flag_test_and_set(&busy)) {
        return ESP_ERR_INVALID_STATE;
    }
    if (context) {
        atomic_flag_clear(&busy);
        return ESP_ERR_INVALID_STATE;
    }
    uint32_t caps = (config && config->use_psram) ? MALLOC_CAP_SPIRAM : MALLOC_CAP_INTERNAL;
    esp_err_t err = ESP_OK;
    context = heap_caps_calloc(1, sizeof(*context), caps | MALLOC_CAP_8BIT);
    if (context) {
        s64_phase_map = heap_caps_aligned_alloc(16, 512 * sizeof(S64PhaseRow), caps | MALLOC_CAP_8BIT);
    }
    if (!context || !s64_phase_map) {
        err = ESP_ERR_NO_MEM;
    } else if ((uintptr_t)ltvox_mini_voices_end - (uintptr_t)ltvox_mini_voices != 3 * sizeof(LtSpeaker) ||
               s64_init(context, ltvox_mini_blob,
                       (uintptr_t)ltvox_mini_blob_end - (uintptr_t)ltvox_mini_blob) != S64_OK) {
        err = ESP_ERR_INVALID_CRC;
    } else if (!config || !config->use_caller_task) {
        start = xSemaphoreCreateBinary();
        done = xSemaphoreCreateBinary();
        if (!start || !done ||
            xTaskCreatePinnedToCore(run_worker, "ltvox_mini", 12288, NULL,
                                    tskIDLE_PRIORITY + 1, &worker, 0) != pdPASS) {
            err = ESP_ERR_NO_MEM;
        }
    }
#ifdef LTVOX_MINI_S3_OPT
    if (err == ESP_OK) {
        // Only after all required allocations. The worker is waiting for
        // its first request, and busy still excludes concurrent callers.
        s64_band_weights = (const int8_t *)context->voice.model + S64_QOFFSET + S64_BAND;
        if (caps == MALLOC_CAP_SPIRAM) {
            // Keep this optional copy out of internal RAM by default.
            // If the selected heap is full, keep the aligned Flash view.
#if defined(LTVOX_MINI_INTERNAL_BAND_CACHE)
            const uint32_t band_caps = MALLOC_CAP_INTERNAL;
#else
            const uint32_t band_caps = MALLOC_CAP_SPIRAM;
#endif
            const size_t bytes = S64_WEIGHTS - S64_BAND;
            band_ram = heap_caps_aligned_alloc(16, bytes, band_caps | MALLOC_CAP_8BIT);
            if (band_ram) {
                memcpy(band_ram, s64_band_weights, bytes);
                s64_band_weights = band_ram;
            }
        }
    }
#endif
    if (err != ESP_OK) {
        release_resources();
    }
    atomic_flag_clear(&busy);
    return err;
}

esp_err_t ltvox_mini_say_at_speed(const char *text, uint32_t speed_q16,
                                  ltvox_mini_output_t output, void *user)
{
    return ltvox_mini_say_voice(text, LTVOX_MINI_VOICE_DEFAULT, speed_q16, output, user);
}

esp_err_t ltvox_mini_say_voice(const char *text, unsigned voice, uint32_t speed_q16,
                               ltvox_mini_output_t output, void *user)
{
    if (!text || !*text || !output || voice < 1 || voice > 3 ||
        speed_q16 < 32768 || speed_q16 > 131072) {
        return ESP_ERR_INVALID_ARG;
    }
    if (atomic_flag_test_and_set(&busy)) {
        return ESP_ERR_INVALID_STATE;
    }
    request_t req = {.text = text, .voice = voice, .speed = speed_q16, .output = output, .user = user};
    if (!context) {
        req.result = ESP_ERR_INVALID_STATE;
    } else if (worker) {
        pending = &req;
        xSemaphoreGive(start);
        xSemaphoreTake(done, portMAX_DELAY);
        pending = NULL;
    } else {
#if !CONFIG_FREERTOS_UNICORE
        if (xTaskGetCoreID(xTaskGetCurrentTaskHandle()) != 0) {
            atomic_flag_clear(&busy);
            return ESP_ERR_INVALID_STATE;
        }
#endif
        req.result = synthesize(&req);
    }
    atomic_flag_clear(&busy);
    return req.result;
}

esp_err_t ltvox_mini_say(const char *text, ltvox_mini_output_t output, void *user)
{
    return ltvox_mini_say_at_speed(text, LTVOX_MINI_SPEED_NORMAL, output, user);
}

esp_err_t ltvox_mini_deinit(void)
{
    if (atomic_flag_test_and_set(&busy)) {
        return ESP_ERR_INVALID_STATE;
    }
    bool initialized = context != NULL;
    if (initialized) {
        release_resources();
    }
    atomic_flag_clear(&busy);
    return initialized ? ESP_OK : ESP_ERR_INVALID_STATE;
}
