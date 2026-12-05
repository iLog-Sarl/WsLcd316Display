#include "ws316_lvgl_port.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_ops.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "ws316_board.h"
#include "ws316_st7701.h"

namespace ws316::display {
namespace {

constexpr const char *TAG = "lvgl_port";

// Hauteur (en lignes paysage) du tampon de rendu. 16 lignes × 820 px × 2 octets
// = 26 Ko, deux fois (rendu + rotation) : ~52 Ko de SRAM interne.
// Rendu en SRAM : plus rapide, et la PSRAM reste à l'écran (tampons de rebond).
constexpr int kBufferLines = 16;
constexpr uint32_t kTaskStack = 10 * 1024;  // rendu TrueType (stb_truetype) compris
constexpr UBaseType_t kTaskPriority = 3;
constexpr BaseType_t kTaskCore = 1;

esp_lcd_panel_handle_t s_panel = nullptr;
lv_display_t *s_display = nullptr;
SemaphoreHandle_t s_mutex = nullptr;
uint8_t *s_rotate_buf = nullptr;
uint8_t s_backlight = 100;

// Compteurs de render_stats_take(), écrits par la tâche LVGL
portMUX_TYPE s_stats_mux = portMUX_INITIALIZER_UNLOCKED;
RenderStats s_stats = {};
int64_t s_stats_since_us = 0;

uint32_t tick_ms() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }

void *alloc_fast(size_t size) {
    void *p = heap_caps_aligned_alloc(64, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!p) {
        ESP_LOGW(TAG, "SRAM insuffisante pour %u octets : tampon en PSRAM", (unsigned)size);
        p = heap_caps_aligned_alloc(64, size, MALLOC_CAP_SPIRAM);
    }
    return p;
}

void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    lv_area_t dest = *area;
    const lv_display_rotation_t rotation = lv_display_get_rotation(disp);
    if (rotation != LV_DISPLAY_ROTATION_0) {
        const lv_color_format_t cf = lv_display_get_color_format(disp);
        const int32_t w = lv_area_get_width(area);
        const int32_t h = lv_area_get_height(area);
        const uint32_t src_stride = lv_draw_buf_width_to_stride(w, cf);
        lv_display_rotate_area(disp, &dest);
        const uint32_t dest_stride = lv_draw_buf_width_to_stride(lv_area_get_width(&dest), cf);
        lv_draw_sw_rotate(px_map, s_rotate_buf, w, h, src_stride, dest_stride, rotation, cf);
        px_map = s_rotate_buf;
    }
    // Copie synchrone dans le tampon d'image : le tampon de rendu est libre aussitôt.
    const int64_t t0 = esp_timer_get_time();
    esp_lcd_panel_draw_bitmap(s_panel, dest.x1, dest.y1, dest.x2 + 1, dest.y2 + 1, px_map);
    const uint32_t us = static_cast<uint32_t>(esp_timer_get_time() - t0);
    portENTER_CRITICAL(&s_stats_mux);
    s_stats.flush_us += us;
    s_stats.flushed_px += static_cast<uint32_t>(lv_area_get_size(&dest));
    portEXIT_CRITICAL(&s_stats_mux);
    lv_display_flush_ready(disp);
}

void lvgl_task(void *) {
    for (;;) {
        uint32_t wait_ms = 5;
        if (xSemaphoreTakeRecursive(s_mutex, portMAX_DELAY) == pdTRUE) {
            const int64_t t0 = esp_timer_get_time();
            wait_ms = lv_timer_handler();
            const uint32_t us = static_cast<uint32_t>(esp_timer_get_time() - t0);
            xSemaphoreGiveRecursive(s_mutex);
            portENTER_CRITICAL(&s_stats_mux);
            s_stats.busy_us += us;
            if (us > s_stats.max_frame_us) s_stats.max_frame_us = us;
            portEXIT_CRITICAL(&s_stats_mux);
        }
        wait_ms = LV_CLAMP(2, wait_ms, 30);
        vTaskDelay(pdMS_TO_TICKS(wait_ms));
    }
}

void log_cb(lv_log_level_t, const char *buf) { Serial.print(buf); }

}  // namespace

bool lvgl_port_init(lv_display_rotation_t rotation) {
    s_panel = st7701_create();
    if (!s_panel) return false;

    s_mutex = xSemaphoreCreateRecursiveMutex();

    lv_init();
    lv_tick_set_cb(tick_ms);
    lv_log_register_print_cb(log_cb);

    s_display = lv_display_create(board::kPanelWidth, board::kPanelHeight);
    lv_display_set_color_format(s_display, LV_COLOR_FORMAT_RGB565);

    const size_t buf_px = static_cast<size_t>(board::kPanelHeight) * kBufferLines;  // 820 px de large en paysage
    const size_t buf_bytes = buf_px * sizeof(uint16_t);
    uint8_t *draw_buf = static_cast<uint8_t *>(alloc_fast(buf_bytes));
    s_rotate_buf = static_cast<uint8_t *>(alloc_fast(buf_bytes));
    if (!draw_buf || !s_rotate_buf) {
        ESP_LOGE(TAG, "Allocation des tampons LVGL impossible");
        return false;
    }
    // Un seul tampon suffit : le vidage est synchrone (copie CPU vers la PSRAM).
    lv_display_set_buffers(s_display, draw_buf, nullptr, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_display, flush_cb);
    lv_display_set_rotation(s_display, rotation);

#if LV_USE_PERF_MONITOR
    lv_sysmon_hide_performance(s_display);  // affiché à la demande : lv_sysmon_show_performance()
#endif

    xTaskCreatePinnedToCore(lvgl_task, "lvgl", kTaskStack, nullptr, kTaskPriority, nullptr, kTaskCore);
    ESP_LOGI(TAG, "LVGL %d.%d.%d prêt, écran logique %dx%d", lv_version_major(), lv_version_minor(),
             lv_version_patch(), lv_display_get_horizontal_resolution(s_display),
             lv_display_get_vertical_resolution(s_display));
    return true;
}

lv_display_t *lvgl_display() { return s_display; }

RenderStats render_stats_take() {
    const int64_t now = esp_timer_get_time();
    portENTER_CRITICAL(&s_stats_mux);
    RenderStats st = s_stats;
    s_stats = {};
    st.window_us = static_cast<uint32_t>(now - s_stats_since_us);
    s_stats_since_us = now;
    portEXIT_CRITICAL(&s_stats_mux);
    return st;
}

bool lvgl_lock(uint32_t timeout_ms) {
    if (!s_mutex) return false;
    const TickType_t ticks = timeout_ms == UINT32_MAX ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_mutex, ticks) == pdTRUE;
}

void lvgl_unlock() {
    if (s_mutex) xSemaphoreGiveRecursive(s_mutex);
}

// --- Rétroéclairage : PWM 50 kHz, 8 bits, actif à l'état bas ---

void backlight_init(uint8_t percent) {
    ledcAttach(board::kBacklight, 50000, 8);
    backlight_set(percent);
}

void backlight_set(uint8_t percent) {
    s_backlight = percent > 100 ? 100 : percent;
    const uint32_t level = (s_backlight * 255u) / 100u;
    ledcWrite(board::kBacklight, 255u - level);
}

uint8_t backlight_get() { return s_backlight; }

}  // namespace ws316::display
