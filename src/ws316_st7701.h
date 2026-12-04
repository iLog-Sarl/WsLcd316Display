// Pilote de la dalle ST7701 (320×820) de la Waveshare ESP32-S3-LCD-3.16.
//
// Le ST7701 se configure par un SPI 3 fils (bit D/C + 8 bits), généré ici en
// logiciel, puis reçoit les pixels en continu sur le bus RGB565 parallèle, piloté
// par le périphérique LCD_CAM de l'ESP32-S3 (esp_lcd, tampon d'image en PSRAM,
// tampons de rebond en SRAM). Réglages et mesures : README.md.
#pragma once

#include <esp_lcd_panel_ops.h>
#include <stdint.h>

namespace ws316::display {

// Hauteur d'un tampon de rebond, en lignes natives (320 px). L'image (820 lignes)
// doit en être un multiple pair : 820 = 20 × 41.
constexpr int kBounceLines = 41;

// Temps que l'écran met à consommer un tampon de rebond (µs) : l'interruption
// doit avoir rempli l'autre avant. ~1130 µs à 14 MHz.
uint32_t bounce_budget_us();

// Réinitialise la dalle, envoie la séquence d'init du fabricant et démarre le
// balayage RGB. Retourne nullptr en cas d'échec (détail dans le journal série).
// Appelée par lvgl_port_init() ; à utiliser seule pour piloter la dalle sans LVGL.
esp_lcd_panel_handle_t st7701_create();

}  // namespace ws316::display
