# WsLcd316Display

*English version: [README.md](README.md)*

Écran de la **Waveshare ESP32-S3-LCD-3.16** (ESP32-S3R8, dalle IPS 320 × 820, contrôleur
ST7701 en RGB565 parallèle) avec **LVGL 9**, en paysage 820 × 320. La bibliothèque contient
le brochage de la carte, l'initialisation du ST7701, le pilote RGB et la liaison LVGL avec des
**réglages mesurés et validés sur la carte**, plus deux outils de diagnostic.

## Démo

**[Waveshare-ESP32-S3-LCD-3.16-Demo](https://github.com/iLog-Sarl/Waveshare-ESP32-S3-LCD-3.16-Demo)**
est une application complète bâtie sur cette bibliothèque. C'est aussi le projet où ses
réglages ont été trouvés et mesurés :

- trois tableaux LVGL animés pilotés par le bouton BOOT : météo du monde (Open-Meteo),
  accélération & gyroscope (QMI8658), système ESP32-S3 avec courbe du signal Wi-Fi en
  direct et horloge à aiguilles ;
- Wi-Fi, NTP, RTC et capteurs dans leurs propres tâches, à côté d'un écran qui reste stable ;
- diagnostic série avec la sonde de latence et les statistiques de rendu de cette
  bibliothèque.

La cloner à côté de la bibliothèque (`repos\Arduino\Démos\…` et
`repos\Arduino\libraries\WsLcd316Display`) : elle y fait référence par
`symlink://../../libraries/WsLcd316Display`.

## Réglages validés

| Réglage | Valeur | Démo Waveshare | Où |
|---|---|---|---|
| Fréquence pixel (PCLK) | **14 MHz** (~40 images/s) | 18 MHz | `ws316_board.h` |
| Tampons de rebond (SRAM) | **2 × 41 lignes** (2 × 26 Ko) | 10 lignes | `ws316_st7701.h` |
| Tampon d'image | 1, en PSRAM (525 Ko) | 2 | `ws316_st7701.cpp` |
| Tampon de rendu LVGL | 16 lignes × 820 px, en SRAM, + tampon de rotation | PSRAM | `ws316_lvgl_port.cpp` |
| Paysage | rotation logicielle au vidage (`lv_draw_sw_rotate`) | idem | `ws316_lvgl_port.cpp` |
| Tâche LVGL | cœur 1, priorité 3, pile 10 Ko (TinyTTF compris) | | `ws316_lvgl_port.cpp` |
| Mémoire LVGL | allocateur intégré, réserve de 2 Mo en PSRAM | `malloc` | `extras/lv_conf.h` |
| Assertion LVGL | `abort()` (redémarrage avec trace) | `while(1)` | `extras/lv_conf.h` |

Côté application : `WiFi.persistent(false)` (pas d'écriture flash, qui coupe le cache et
retarde l'écran) et ne pas lire un bouton dans un minuteur LVGL (voir Pièges).

## Pourquoi ces valeurs (mesures sur la carte)

La dalle n'a pas de mémoire d'image : l'ESP32-S3 la balaie en continu depuis un tampon
d'image en PSRAM. Le DMA de l'écran lit deux **tampons de rebond** en SRAM, qu'une
interruption remplit depuis la PSRAM pendant que l'autre est envoyé. Elle doit avoir fini
avant que l'écran ait consommé l'autre tampon.

- Recopie PSRAM → SRAM d'un tampon de 41 lignes (26 Ko) : **~430 µs** au mieux
  (`diag::measure_bounce_copy`, ~61 Mo/s, lignes de cache de 32 octets du core Arduino
  précompilé), davantage quand le rendu et le Wi-Fi chargent la PSRAM.
- Temps de consommation d'un tampon (`display::bounce_budget_us()`) :
  41 × (320 + 66) / PCLK, soit **879 µs à 18 MHz**, **1130 µs à 14 MHz**.

| Essai | Résultat |
|---|---|
| 10 lignes, 18 MHz (démo) | marge 0,2 ms : image qui saute par moments, petites marques blanches sur les écrans animés |
| 41 lignes, 18 MHz | tableaux animés stables ; sur un écran statique (texte clair sur fond sombre) : bandes verticales de ~4 mm qui apparaissent et disparaissent, image décalée de quelques mm |
| sans tampons de rebond (DMA direct depuis la PSRAM), 18 MHz | image cassée qui saute en permanence : la PSRAM ne suit pas |
| **41 lignes, 14 MHz** | **stable sur tous les écrans, Wi-Fi actif** |

En paysage, un tampon de N lignes natives est une **bande verticale** de N pixels : un
tampon rempli en retard donne une bande d'image décalée ou périmée, puis l'image se recale.

### Ce qui retarde la recopie : le rendu, pas seulement le Wi-Fi

La flash et la PSRAM partagent le même bus (MSPI) et le même cache. Un rendu qui lit
beaucoup la flash ralentit la recopie de l'interruption autant qu'un rendu qui écrit en
PSRAM. Mesuré sur la démo (décembre 2026), avec `render_stats_take()` et la sonde de
latence :

| Cause | Effet mesuré | Parade |
|---|---|---|
| Crénage TinyTTF (`LV_FONT_KERNING_NORMAL`) : tables de la police relues en flash pour chaque paire de lettres, sans cache | page à texte et courbe : 58–68 % du cœur 1 → 18 % sans crénage | `LV_FONT_KERNING_NONE` |
| Glyphe TrueType absent du cache, tracé par stb_truetype à la première visite d'un écran | image de ~650 ms, interruption retardée de 1,7 ms (budget 1,13 ms) : **image décalée** | caches de glyphes assez grands pour toute l'interface, et chaque écran dessiné une fois au démarrage, rétroéclairage éteint |
| Label réécrit à l'identique chaque seconde | redessiné quand même | ne changer le texte que s'il diffère |
| Aiguilles `lv_scale_set_line_needle_value` : la ligne part du coin du cadran | tout le cadran redessiné chaque seconde (~290 ms) | lignes indépendantes, chacune dans son cadre serré |

Après ces parades, la latence maximale est la même sur tous les écrans (~1,0–1,25 ms).

### Régler une autre dalle RGB

1. Mesurer la recopie d'un tampon : `diag::measure_bounce_copy(lignes × largeur × 2)` (minimum).
2. Budget = lignes × (largeur + porches horizontaux) / PCLK. Viser un budget **≥ 2,5 ×** la
   recopie ; sinon baisser PCLK (sans descendre sous ~35 images/s) avant d'agrandir les
   tampons (le rapport recopie / budget ne change pas avec la taille).
3. La hauteur de l'image doit être un **multiple pair** de la hauteur du tampon (exigence
   d'ESP-IDF 5.5), d'où 41 pour 820.
4. Vérifier à l'écran sur une page statique à fond sombre, Wi-Fi actif : c'est là que les
   défauts se voient.

## Utilisation

`platformio.ini` (core Arduino 3.x par pioarduino, PSRAM octale) :

```ini
platform  = https://github.com/pioarduino/platform-espressif32/releases/download/55.03.311/platform-espressif32.zip
framework = arduino
board = esp32-s3-devkitc1-n16r8
board_build.arduino.memory_type = qio_opi
board_build.flash_mode          = qio
board_build.partitions          = default_16MB.csv
board_upload.flash_size         = 16MB
build_flags =
    -D ARDUINO_USB_MODE=1
    -D ARDUINO_USB_CDC_ON_BOOT=1
    -D LV_CONF_INCLUDE_SIMPLE
    -I include
lib_deps =
    lvgl/lvgl@9.3.0
    symlink://<chemin relatif vers>/WsLcd316Display
```

Copier `extras/lv_conf.h` dans `include/` du projet (TinyTTF, moniteur de performances,
réserve LVGL en PSRAM ; à adapter). Puis :

```cpp
#include <WsLcd316Display.h>
using namespace ws316;

void setup() {
    display::backlight_init(0);
    display::lvgl_port_init();               // paysage ; _270 pour le retourner
    { display::LvglLock lock; /* interface LVGL */ }
    display::backlight_set(100);
}
```

Exemple complet : `examples/Minimal` (compile depuis ce dossier : `pio run`). Application
complète (trois tableaux animés, Wi-Fi, capteurs) :
[Waveshare-ESP32-S3-LCD-3.16-Demo](https://github.com/iLog-Sarl/Waveshare-ESP32-S3-LCD-3.16-Demo).

Diagnostic : `display::render_stats_take()` rend, depuis l'appel précédent, le temps passé
dans `lv_timer_handler` (et son plus long passage), le temps de recopie vers l'image en
PSRAM et le nombre de pixels recopiés. Avec `diag::latency_take()`, on repère l'écran ou
le moment qui retarde l'interruption de l'écran (voir le tableau ci-dessus).

## Contenu

```
src/WsLcd316Display.h   en-tête unique
src/ws316_board.h       brochage et timings (ws316::board)
src/ws316_st7701.*      init ST7701 (SPI 3 fils logiciel) + panneau RGB esp_lcd (ws316::display)
src/ws316_lvgl_port.*   LVGL : rotation, tâche, verrou, rétroéclairage, charge du rendu (ws316::display)
src/ws316_diag.*        sonde de latence à 4 kHz, mesure de recopie (ws316::diag)
extras/lv_conf.h        configuration LVGL validée
examples/Minimal/       exemple
```

## Pièges

- **GPIO0/1/2 partagés** entre l'init SPI du ST7701, le bouton BOOT (GPIO0) et la carte TF :
  la bibliothèque ne parle au ST7701 qu'au démarrage ; ensuite `pinMode(0, INPUT_PULLUP)`.
- **Rétroéclairage actif à l'état bas** (GPIO6) : géré par `backlight_set()`.
- Appeler `lvgl_port_init()` depuis `setup()` : l'interruption de l'écran est allouée sur le
  cœur appelant (1), celui de la tâche LVGL.
- Tout appel LVGL hors de la tâche LVGL : sous `LvglLock`.
- **Bouton lu dans un minuteur LVGL** : il n'est échantillonné qu'entre deux rendus et rate le
  relâchement d'un double clic sur un écran chargé ; le lire dans une tâche à période fixe.
- Polices compilées de LVGL sans accents : TinyTTF avec une TTF embarquée (`extras/lv_conf.h`
  l'active) ; les `LV_SYMBOL_*` absents de la TTF journalisent « cache not allocated » à
  chaque recherche : les renvoyer directement à la police de repli.
- Windows + pyserial : ouvrir le port USB avec DTR/RTS actifs (défaut) peut redémarrer la carte.
- Pas encore essayé : lignes de cache de 64 octets et code en PSRAM (`custom_sdkconfig` de
  pioarduino, comme le sdkconfig ESP-IDF de Waveshare), qui accéléreraient la recopie.

## Versions validées

pioarduino 55.03.311 (Arduino-ESP32 3.3.11, ESP-IDF 5.5), LVGL 9.3.0.
