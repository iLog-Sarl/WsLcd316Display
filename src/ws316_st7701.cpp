#include "ws316_st7701.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_lcd_panel_rgb.h>
#include <esp_log.h>
#include <esp_rom_sys.h>

#include "ws316_board.h"

namespace ws316::display {
namespace {

constexpr const char *TAG = "st7701";

struct InitCmd {
    uint8_t cmd;
    uint8_t len;
    uint16_t delay_ms;
    uint8_t data[16];
};

// Séquence d'initialisation fournie par Waveshare pour cette dalle
// (exemple 08_LVGL_V9_Test, lvgl_port.c). Ne pas modifier sans la fiche dalle.
constexpr InitCmd kInitSequence[] = {
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x13}},
    {0xEF, 1, 0, {0x08}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x10}},
    {0xC0, 2, 0, {0xE5, 0x02}},
    {0xC1, 2, 0, {0x15, 0x0A}},
    {0xC2, 2, 0, {0x07, 0x02}},
    {0xCC, 1, 0, {0x10}},
    {0xB0, 16, 0, {0x00, 0x08, 0x51, 0x0D, 0xCE, 0x06, 0x00, 0x08, 0x08, 0x24, 0x05, 0xD0, 0x0F, 0x6F, 0x36, 0x1F}},
    {0xB1, 16, 0, {0x00, 0x10, 0x4F, 0x0C, 0x11, 0x05, 0x00, 0x07, 0x07, 0x18, 0x02, 0xD3, 0x11, 0x6E, 0x34, 0x1F}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x11}},
    {0xB0, 1, 0, {0x4D}},
    {0xB1, 1, 0, {0x37}},
    {0xB2, 1, 0, {0x87}},
    {0xB3, 1, 0, {0x80}},
    {0xB5, 1, 0, {0x4A}},
    {0xB7, 1, 0, {0x85}},
    {0xB8, 1, 0, {0x21}},
    {0xB9, 2, 0, {0x00, 0x13}},
    {0xC0, 1, 0, {0x09}},
    {0xC1, 1, 0, {0x78}},
    {0xC2, 1, 0, {0x78}},
    {0xD0, 1, 0, {0x88}},
    {0xE0, 3, 100, {0x80, 0x00, 0x02}},
    {0xE1, 11, 0, {0x0F, 0xA0, 0x00, 0x00, 0x10, 0xA0, 0x00, 0x00, 0x00, 0x60, 0x60}},
    {0xE2, 13, 0, {0x30, 0x30, 0x60, 0x60, 0x45, 0xA0, 0x00, 0x00, 0x46, 0xA0, 0x00, 0x00, 0x00}},
    {0xE3, 4, 0, {0x00, 0x00, 0x33, 0x33}},
    {0xE4, 2, 0, {0x44, 0x44}},
    {0xE5, 16, 0, {0x0F, 0x4A, 0xA0, 0xA0, 0x11, 0x4A, 0xA0, 0xA0, 0x13, 0x4A, 0xA0, 0xA0, 0x15, 0x4A, 0xA0, 0xA0}},
    {0xE6, 4, 0, {0x00, 0x00, 0x33, 0x33}},
    {0xE7, 2, 0, {0x44, 0x44}},
    {0xE8, 16, 0, {0x10, 0x4A, 0xA0, 0xA0, 0x12, 0x4A, 0xA0, 0xA0, 0x14, 0x4A, 0xA0, 0xA0, 0x16, 0x4A, 0xA0, 0xA0}},
    {0xEB, 7, 0, {0x02, 0x00, 0x4E, 0x4E, 0xEE, 0x44, 0x00}},
    {0xED, 16, 0, {0xFF, 0xFF, 0x04, 0x56, 0x72, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x27, 0x65, 0x40, 0xFF, 0xFF}},
    {0xEF, 6, 0, {0x08, 0x08, 0x08, 0x40, 0x3F, 0x64}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x13}},
    {0xE8, 2, 0, {0x00, 0x0E}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x00}},
    {0x11, 0, 120, {}},                     // Sleep Out
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x13}},
    {0xE8, 2, 10, {0x00, 0x0C}},
    {0xE8, 2, 0, {0x00, 0x00}},
    {0xFF, 5, 0, {0x77, 0x01, 0x00, 0x00, 0x00}},
    {0x3A, 1, 0, {0x55}},                   // COLMOD : RGB565
    {0x36, 1, 0, {0x00}},                   // MADCTL : ordre RGB
    {0x35, 1, 0, {0x00}},                   // Tearing effect ON
    {0x29, 0, 20, {}},                      // Display ON
};

// --- SPI 3 fils logiciel (mode 0, ~500 kHz, comme le pilote esp_lcd de Waveshare) ---

inline void line(int pin, int level) { gpio_set_level(static_cast<gpio_num_t>(pin), level); }

void spi_write9(bool is_data, uint8_t value) {
    constexpr uint32_t kHalfPeriodUs = 1;
    line(board::kLcdSpiCs, 0);
    esp_rom_delay_us(kHalfPeriodUs);
    const uint16_t word = (static_cast<uint16_t>(is_data) << 8) | value;  // bit D/C en tête
    for (int bit = 8; bit >= 0; --bit) {
        line(board::kLcdSpiSda, (word >> bit) & 1);
        line(board::kLcdSpiSck, 0);
        esp_rom_delay_us(kHalfPeriodUs);
        line(board::kLcdSpiSck, 1);                 // échantillonné sur front montant
        esp_rom_delay_us(kHalfPeriodUs);
    }
    line(board::kLcdSpiSck, 0);
    line(board::kLcdSpiSda, 0);
    esp_rom_delay_us(kHalfPeriodUs);
    line(board::kLcdSpiCs, 1);
    esp_rom_delay_us(kHalfPeriodUs);
}

void send(uint8_t cmd, const uint8_t *data, size_t len) {
    spi_write9(false, cmd);
    for (size_t i = 0; i < len; ++i) spi_write9(true, data[i]);
}

void spi_pins_init() {
    gpio_config_t io = {};
    io.pin_bit_mask = (1ULL << board::kLcdSpiCs) | (1ULL << board::kLcdSpiSck) |
                      (1ULL << board::kLcdSpiSda) | (1ULL << board::kLcdReset);
    io.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io);
    line(board::kLcdSpiCs, 1);
    line(board::kLcdSpiSck, 0);
    line(board::kLcdSpiSda, 0);
}

void hardware_reset() {
    line(board::kLcdReset, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    line(board::kLcdReset, 1);
    vTaskDelay(pdMS_TO_TICKS(120));
}

void send_init_sequence() {
    // Préambule du pilote esp_lcd_st7701 : page de commandes 0, MADCTL, COLMOD 16 bits
    static const uint8_t kBank0[] = {0x77, 0x01, 0x00, 0x00, 0x00};
    static const uint8_t kMadctl[] = {0x00};
    static const uint8_t kColmod[] = {0x50};
    send(0xFF, kBank0, sizeof(kBank0));
    send(0x36, kMadctl, 1);
    send(0x3A, kColmod, 1);

    for (const InitCmd &c : kInitSequence) {
        send(c.cmd, c.data, c.len);
        if (c.delay_ms) vTaskDelay(pdMS_TO_TICKS(c.delay_ms));
    }
}

}  // namespace

static_assert(board::kPanelHeight % (2 * kBounceLines) == 0, "image = multiple pair du tampon de rebond");

uint32_t bounce_budget_us() {
    const uint64_t line_clk = board::kPanelWidth + board::kHsyncPulse + board::kHsyncBack + board::kHsyncFront;
    return static_cast<uint32_t>(kBounceLines * line_clk * 1000000ULL / board::kPclkHz);
}

esp_lcd_panel_handle_t st7701_create() {
    esp_lcd_rgb_panel_config_t cfg = {};
    cfg.clk_src = LCD_CLK_SRC_DEFAULT;
    cfg.timings.pclk_hz = board::kPclkHz;
    cfg.timings.h_res = board::kPanelWidth;
    cfg.timings.v_res = board::kPanelHeight;
    cfg.timings.hsync_pulse_width = board::kHsyncPulse;
    cfg.timings.hsync_back_porch = board::kHsyncBack;
    cfg.timings.hsync_front_porch = board::kHsyncFront;
    cfg.timings.vsync_pulse_width = board::kVsyncPulse;
    cfg.timings.vsync_back_porch = board::kVsyncBack;
    cfg.timings.vsync_front_porch = board::kVsyncFront;
    cfg.data_width = 16;
    cfg.bits_per_pixel = 16;
    cfg.num_fbs = 1;
    // Tampons de rebond en SRAM : le DMA lit la SRAM ; une interruption les
    // remplit depuis l'image en PSRAM. Indispensables : sans eux (DMA direct
    // depuis la PSRAM), l'image saute en permanence, la PSRAM ne suit pas.
    // Mesuré : la recopie de 41 lignes prend ~430 µs ; à 14 MHz l'écran consomme
    // un tampon en 1,13 ms (voir board::kPclkHz). 820 = 20 × 41 : l'image doit
    // être un multiple (pair) du tampon.
    cfg.bounce_buffer_size_px = kBounceLines * board::kPanelWidth;
    cfg.dma_burst_size = 64;
    cfg.hsync_gpio_num = board::kLcdHsync;
    cfg.vsync_gpio_num = board::kLcdVsync;
    cfg.de_gpio_num = board::kLcdDe;
    cfg.pclk_gpio_num = board::kLcdPclk;
    cfg.disp_gpio_num = -1;
    for (int i = 0; i < 16; ++i) cfg.data_gpio_nums[i] = board::kLcdData[i];
    cfg.flags.fb_in_psram = 1;

    esp_lcd_panel_handle_t panel = nullptr;
    esp_err_t err = esp_lcd_new_rgb_panel(&cfg, &panel);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_new_rgb_panel : %s", esp_err_to_name(err));
        return nullptr;
    }

    spi_pins_init();
    hardware_reset();
    send_init_sequence();

    err = esp_lcd_panel_init(panel);  // démarre le balayage RGB continu
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_lcd_panel_init : %s", esp_err_to_name(err));
        esp_lcd_panel_del(panel);
        return nullptr;
    }
    ESP_LOGI(TAG, "Dalle ST7701 %dx%d prête", board::kPanelWidth, board::kPanelHeight);
    return panel;
}

}  // namespace ws316::display
