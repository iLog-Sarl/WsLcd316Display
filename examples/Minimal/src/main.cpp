// Exemple minimal WsLcd316Display : paysage 820×320, un texte, et la marge des
// tampons de rebond mesurée sur la carte (journal série).
#include <Arduino.h>
#include <WsLcd316Display.h>

using namespace ws316;

void setup() {
    Serial.begin(115200);

    display::backlight_init(0);         // éteint tant que la première image n'est pas prête
    if (!display::lvgl_port_init()) {   // dalle + LVGL + tâche de rendu (cœur 1)
        Serial.println("Écran non initialisé");
        return;
    }
    {
        display::LvglLock lock;          // tout appel LVGL hors de sa tâche : sous verrou
        lv_obj_t *scr = lv_screen_active();
        lv_obj_set_style_bg_color(scr, lv_color_hex(0x0B1120), 0);
        lv_obj_t *label = lv_label_create(scr);
        lv_label_set_text(label, "Waveshare ESP32-S3-LCD-3.16");
        lv_obj_set_style_text_color(label, lv_color_white(), 0);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_28, 0);
        lv_obj_center(label);
    }
    delay(100);
    display::backlight_set(100);

    // Marge des tampons de rebond : la recopie doit rester nettement sous le budget
    const diag::CopyStats c = diag::measure_bounce_copy(display::kBounceLines * board::kPanelWidth * 2);
    Serial.printf("Tampon de rebond : recopie %lu µs (min), budget %lu µs\n", (unsigned long)c.min_us,
                  (unsigned long)display::bounce_budget_us());
}

void loop() { delay(1000); }
