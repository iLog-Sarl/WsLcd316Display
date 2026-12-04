#include "ws316_diag.h"

#include <driver/gptimer.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <string.h>

namespace ws316::diag {
namespace {

constexpr uint32_t kPeriodUs = 250;  // 4 kHz

volatile int64_t s_last_us = 0;
volatile uint32_t s_max_gap_us = 0;
volatile uint32_t s_late = 0;
portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

bool IRAM_ATTR on_alarm(gptimer_handle_t, const gptimer_alarm_event_data_t *, void *) {
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&s_lock);
    if (s_last_us) {
        const uint32_t gap = static_cast<uint32_t>(now - s_last_us);
        if (gap > s_max_gap_us) s_max_gap_us = gap;
        if (gap > kLateUs) s_late = s_late + 1;
    }
    s_last_us = now;
    portEXIT_CRITICAL_ISR(&s_lock);
    return false;
}

}  // namespace

bool latency_probe_start() {
    gptimer_handle_t timer = nullptr;
    gptimer_config_t cfg = {};
    cfg.clk_src = GPTIMER_CLK_SRC_DEFAULT;
    cfg.direction = GPTIMER_COUNT_UP;
    cfg.resolution_hz = 1000000;
    if (gptimer_new_timer(&cfg, &timer) != ESP_OK) return false;

    gptimer_event_callbacks_t cbs = {};
    cbs.on_alarm = on_alarm;
    gptimer_alarm_config_t alarm = {};
    alarm.alarm_count = kPeriodUs;
    alarm.reload_count = 0;
    alarm.flags.auto_reload_on_alarm = true;
    return gptimer_register_event_callbacks(timer, &cbs, nullptr) == ESP_OK &&
           gptimer_set_alarm_action(timer, &alarm) == ESP_OK && gptimer_enable(timer) == ESP_OK &&
           gptimer_start(timer) == ESP_OK;
}

LatencyStats latency_take() {
    portENTER_CRITICAL(&s_lock);
    const LatencyStats st = {s_max_gap_us, s_late};
    s_max_gap_us = 0;
    s_late = 0;
    portEXIT_CRITICAL(&s_lock);
    return st;
}

CopyStats measure_bounce_copy(size_t bytes, int runs) {
    constexpr size_t kSrcSize = 1024 * 1024;  // > cache de données : chaque morceau est lu à froid
    CopyStats st = {0, 0, 0, false};
    if (runs <= 0 || bytes == 0 || bytes >= kSrcSize) return st;
    auto *dst = static_cast<uint8_t *>(heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    auto *src = static_cast<uint8_t *>(heap_caps_malloc(kSrcSize, MALLOC_CAP_SPIRAM));
    if (dst && src) {
        uint32_t mn = UINT32_MAX, mx = 0;
        uint64_t sum = 0;
        for (int i = 0; i < runs; ++i) {
            const size_t off = (static_cast<size_t>(i) * bytes) % (kSrcSize - bytes);
            const int64_t t = esp_timer_get_time();
            memcpy(dst, src + off, bytes);
            const uint32_t us = static_cast<uint32_t>(esp_timer_get_time() - t);
            mn = us < mn ? us : mn;
            mx = us > mx ? us : mx;
            sum += us;
        }
        st = {mn, static_cast<uint32_t>(sum / runs), mx, true};
    }
    heap_caps_free(dst);
    heap_caps_free(src);
    return st;
}

}  // namespace ws316::diag
