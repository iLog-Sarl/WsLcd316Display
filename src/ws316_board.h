// Brochage et constantes de la carte Waveshare ESP32-S3-LCD-3.16.
// Source : démo officielle Waveshare (ESP32-S3-LCD-3.16-Demo.zip, exemples
// Arduino 08_LVGL_V9_Test, 03_QMI8658_Test, 01_ADC_Test et 09_FactoryProgram).
// Mesures et choix des réglages : README.md de la bibliothèque.
#pragma once

#include <stdint.h>

namespace ws316::board {

// --- Écran : dalle 3,16" IPS 320×820, contrôleur ST7701, interface RGB565 ---
constexpr int kPanelWidth  = 320;   // résolution native (portrait)
constexpr int kPanelHeight = 820;

// Initialisation du ST7701 : SPI 3 fils (9 bits) en logiciel.
// ⚠ Partagé : GPIO0 = bouton BOOT, GPIO1/GPIO2 = carte TF (SDMMC CLK/CMD).
// On n'envoie des commandes au ST7701 qu'au démarrage.
constexpr int kLcdSpiCs  = 0;
constexpr int kLcdSpiSck = 2;
constexpr int kLcdSpiSda = 1;
constexpr int kLcdReset  = 16;

// Bus RGB parallèle 16 bits
constexpr int kLcdDe    = 40;
constexpr int kLcdPclk  = 41;
constexpr int kLcdVsync = 39;
constexpr int kLcdHsync = 38;
// Ordre attendu par esp_lcd : B0..B4, G0..G5, R0..R4
constexpr int kLcdData[16] = {
    21, 5, 45, 48, 47,          // B0..B4
    14, 13, 12, 11, 10, 9,      // G0..G5
    17, 46, 3, 8, 18,           // R0..R4
};

// Timings RGB (porches : valeurs Waveshare). Pixel à 14 MHz → ~40 images/s
// (Waveshare : 18 MHz, ~52 images/s). Plus lent, l'écran laisse plus de temps à
// l'interruption qui remplit les tampons de rebond depuis la PSRAM : 1,13 ms
// par tampon de 41 lignes au lieu de 0,88 ms, pour une recopie de ~0,43 ms.
constexpr uint32_t kPclkHz        = 14 * 1000 * 1000;
constexpr uint32_t kHsyncPulse    = 6;
constexpr uint32_t kHsyncBack     = 30;
constexpr uint32_t kHsyncFront    = 30;
constexpr uint32_t kVsyncPulse    = 40;
constexpr uint32_t kVsyncBack     = 20;
constexpr uint32_t kVsyncFront    = 20;

// Rétroéclairage : PWM actif à l'état BAS (rapport cyclique 0 = pleine luminosité)
constexpr int kBacklight = 6;

// --- Bus I2C partagé : IMU QMI8658 (0x6B) + RTC PCF85063 (0x51) ---
constexpr int kI2cSda = 15;
constexpr int kI2cScl = 7;

// --- Bouton BOOT, seul bouton utilisateur (actif bas) ---
constexpr int kButtonBoot = 0;

// --- Mesure de la tension système : ADC1 canal 3, pont diviseur 1/2 ---
constexpr int   kVsysAdcPin  = 4;
constexpr float kVsysDivider = 2.0f;

}  // namespace ws316::board
