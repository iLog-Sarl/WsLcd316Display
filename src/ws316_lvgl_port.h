// Liaison LVGL 9 ↔ dalle ST7701, en paysage par défaut.
//
// La dalle est native en portrait (320×820) et le contrôleur RGB ne sait pas
// pivoter l'image : LVGL dessine (820×320 en paysage) dans un petit tampon en
// SRAM, que la fonction de vidage tourne avant de le copier dans le tampon
// d'image en PSRAM. LVGL tourne dans sa propre tâche (cœur 1) ; tout appel LVGL
// depuis une autre tâche doit être fait sous verrou (LvglLock).
#pragma once

#include <lvgl.h>

namespace ws316::display {

// Initialise la dalle, LVGL et la tâche de rendu. Retourne false si la dalle
// ne répond pas (l'appelant peut alors continuer sans écran).
// rotation : LV_DISPLAY_ROTATION_90 (paysage, comme la démo Waveshare),
// _270 (paysage retourné), _0 / _180 (portrait).
// À appeler depuis setup() : l'interruption de l'écran est allouée sur ce cœur.
bool lvgl_port_init(lv_display_rotation_t rotation = LV_DISPLAY_ROTATION_90);

lv_display_t *lvgl_display();

bool lvgl_lock(uint32_t timeout_ms = UINT32_MAX);
void lvgl_unlock();

// Verrou RAII : `LvglLock lock;` puis appels LVGL dans la portée.
class LvglLock {
  public:
    LvglLock() : locked_(lvgl_lock()) {}
    ~LvglLock() { if (locked_) lvgl_unlock(); }
    LvglLock(const LvglLock &) = delete;
    LvglLock &operator=(const LvglLock &) = delete;
  private:
    bool locked_;
};

// Rétroéclairage, 0..100 % (PWM 50 kHz, actif à l'état bas)
void backlight_init(uint8_t percent);
void backlight_set(uint8_t percent);
uint8_t backlight_get();

}  // namespace ws316::display
