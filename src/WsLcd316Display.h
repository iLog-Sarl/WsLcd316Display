// WsLcd316Display : écran de la Waveshare ESP32-S3-LCD-3.16 avec LVGL 9.
//
//   #include <WsLcd316Display.h>
//   ws316::display::backlight_init(0);
//   ws316::display::lvgl_port_init();            // paysage 820×320
//   { ws316::display::LvglLock lock; /* créer l'interface LVGL */ }
//   ws316::display::backlight_set(100);
//
// Le projet doit fournir lv_conf.h (modèle validé : extras/lv_conf.h) et
// compiler avec -D LV_CONF_INCLUDE_SIMPLE -I include. Voir README.md.
#pragma once

#include "ws316_board.h"
#include "ws316_diag.h"
#include "ws316_lvgl_port.h"
#include "ws316_st7701.h"
