# WsLcd316Display

*Version française : [README.fr.md](README.fr.md)*

Display driver for the **Waveshare ESP32-S3-LCD-3.16** (ESP32-S3R8, 320 × 820 IPS panel,
ST7701 controller over parallel RGB565) with **LVGL 9**, in landscape 820 × 320. The library
contains the board pinout, the ST7701 initialisation, the RGB driver and the LVGL binding,
with **settings measured and validated on the board**, plus two diagnostic tools.

## Demo

**[Waveshare-ESP32-S3-LCD-3.16-Demo](https://github.com/iLog-Sarl/Waveshare-ESP32-S3-LCD-3.16-Demo)**
is a complete application built on this library, and the project where its settings were
found and measured:

- three animated LVGL screens driven by the BOOT button: world weather (Open-Meteo),
  acceleration & gyroscope (QMI8658), ESP32-S3 system with a live Wi-Fi signal chart and an
  analog clock;
- Wi-Fi, NTP, RTC, sensors in their own tasks, alongside a display that stays stable;
- serial diagnostics using this library's latency probe and render statistics.

Clone it next to the library (`repos\Arduino\Démos\…` and `repos\Arduino\libraries\WsLcd316Display`):
it references the library through `symlink://../../libraries/WsLcd316Display`.

## Validated settings

| Setting | Value | Waveshare demo | Where |
|---|---|---|---|
| Pixel clock (PCLK) | **14 MHz** (~40 frames/s) | 18 MHz | `ws316_board.h` |
| Bounce buffers (SRAM) | **2 × 41 lines** (2 × 26 KB) | 10 lines | `ws316_st7701.h` |
| Frame buffer | 1, in PSRAM (525 KB) | 2 | `ws316_st7701.cpp` |
| LVGL draw buffer | 16 lines × 820 px, in SRAM, + rotation buffer | PSRAM | `ws316_lvgl_port.cpp` |
| Landscape | software rotation at flush (`lv_draw_sw_rotate`) | same | `ws316_lvgl_port.cpp` |
| LVGL task | core 1, priority 3, 10 KB stack (TinyTTF included) | | `ws316_lvgl_port.cpp` |
| LVGL memory | built-in allocator, 2 MB pool in PSRAM | `malloc` | `extras/lv_conf.h` |
| LVGL assert | `abort()` (reboot with a backtrace) | `while(1)` | `extras/lv_conf.h` |

On the application side: `WiFi.persistent(false)` (no flash writes, which disable the cache
and delay the display), and do not read a button from an LVGL timer (see Pitfalls).

## Why these values (measured on the board)

The panel has no frame memory: the ESP32-S3 scans it continuously from a frame buffer in
PSRAM. The display DMA reads two **bounce buffers** in SRAM, which an interrupt fills from
PSRAM while the other one is being sent. The interrupt must finish before the display has
consumed the other buffer.

- PSRAM → SRAM copy of a 41-line buffer (26 KB): **~430 µs** at best
  (`diag::measure_bounce_copy`, ~61 MB/s, 32-byte cache lines in the precompiled Arduino
  core), more when rendering and Wi-Fi load the PSRAM.
- Time to consume one buffer (`display::bounce_budget_us()`):
  41 × (320 + 66) / PCLK, i.e. **879 µs at 18 MHz**, **1130 µs at 14 MHz**.

| Test | Result |
|---|---|
| 10 lines, 18 MHz (Waveshare demo) | 0.2 ms margin: image jumps now and then, small white marks on animated screens |
| 41 lines, 18 MHz | animated screens stable; on a static screen (light text on a dark background): ~4 mm vertical bands that come and go, image shifted by a few mm |
| no bounce buffers (direct DMA from PSRAM), 18 MHz | broken image jumping all the time: the PSRAM cannot keep up |
| **41 lines, 14 MHz** | **stable on every screen, Wi-Fi active** |

In landscape, a buffer of N native lines is a **vertical band** N pixels wide: a buffer
filled too late gives a band of shifted or stale image, then the image realigns.

### What delays the copy: rendering, not only Wi-Fi

Flash and PSRAM share the same bus (MSPI) and the same cache. Rendering that reads a lot
from flash slows down the interrupt's copy as much as rendering that writes to PSRAM.
Measured on the demo (December 2026) with `render_stats_take()` and the latency probe:

| Cause | Measured effect | Fix |
|---|---|---|
| TinyTTF kerning (`LV_FONT_KERNING_NORMAL`): the font tables are re-read from flash for every letter pair, with no cache | page with text and a chart: 58–68 % of core 1 → 18 % without kerning | `LV_FONT_KERNING_NONE` |
| TrueType glyph missing from the cache, rasterized by stb_truetype on the first visit of a screen | ~650 ms frame, interrupt delayed by 1.7 ms (1.13 ms budget): **shifted image** | glyph caches large enough for the whole UI, and every screen drawn once at startup with the backlight off |
| Label rewritten with the same text every second | redrawn anyway | only change the text when it differs |
| `lv_scale_set_line_needle_value` needles: the line starts at the corner of the dial | the whole dial redrawn every second (~290 ms) | independent lines, each in its own tight bounding box |

With these fixes, the maximum latency is the same on every screen (~1.0–1.25 ms).

### Tuning another RGB panel

1. Measure the copy of one buffer: `diag::measure_bounce_copy(lines × width × 2)` (minimum).
2. Budget = lines × (width + horizontal porches) / PCLK. Aim for a budget **≥ 2.5 ×** the
   copy time; otherwise lower PCLK (without going below ~35 frames/s) before enlarging the
   buffers (the copy / budget ratio does not change with the size).
3. The image height must be an **even multiple** of the buffer height (ESP-IDF 5.5
   requirement), hence 41 for 820.
4. Check on the display with a static page on a dark background, Wi-Fi active: that is
   where defects show.

## Usage

`platformio.ini` (Arduino core 3.x through pioarduino, octal PSRAM):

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
    symlink://<relative path to>/WsLcd316Display
```

Copy `extras/lv_conf.h` into the project's `include/` (TinyTTF, performance monitor, LVGL
pool in PSRAM; adjust as needed). Then:

```cpp
#include <WsLcd316Display.h>
using namespace ws316;

void setup() {
    display::backlight_init(0);
    display::lvgl_port_init();               // landscape; _270 to flip it
    { display::LvglLock lock; /* LVGL UI */ }
    display::backlight_set(100);
}
```

Full example: `examples/Minimal` (builds from its folder: `pio run`). Complete application
(three animated screens, Wi-Fi, sensors):
[Waveshare-ESP32-S3-LCD-3.16-Demo](https://github.com/iLog-Sarl/Waveshare-ESP32-S3-LCD-3.16-Demo).

Diagnostics: `display::render_stats_take()` returns, since the previous call, the time spent
in `lv_timer_handler` (and its longest pass), the time spent copying to the frame buffer in
PSRAM, and the number of pixels copied. Together with `diag::latency_take()`, it shows which
screen or moment delays the display interrupt (see the table above).

## Contents

```
src/WsLcd316Display.h   single header
src/ws316_board.h       pinout and timings (ws316::board)
src/ws316_st7701.*      ST7701 init (bit-banged 3-wire SPI) + esp_lcd RGB panel (ws316::display)
src/ws316_lvgl_port.*   LVGL: rotation, task, lock, backlight, render load (ws316::display)
src/ws316_diag.*        4 kHz latency probe, copy measurement (ws316::diag)
extras/lv_conf.h        validated LVGL configuration
examples/Minimal/       example
```

## Pitfalls

- **GPIO0/1/2 are shared** between the ST7701 SPI init, the BOOT button (GPIO0) and the TF
  card: the library only talks to the ST7701 at startup; then `pinMode(0, INPUT_PULLUP)`.
- **Backlight is active low** (GPIO6): handled by `backlight_set()`.
- Call `lvgl_port_init()` from `setup()`: the display interrupt is allocated on the calling
  core (1), the one running the LVGL task.
- Any LVGL call outside the LVGL task: under `LvglLock`.
- **Button read from an LVGL timer**: it is only sampled between two renders and misses the
  release of a double click on a busy screen; read it from a task with a fixed period.
- LVGL's built-in fonts have no accented characters: TinyTTF with an embedded TTF
  (`extras/lv_conf.h` enables it); `LV_SYMBOL_*` glyphs missing from the TTF log
  "cache not allocated" on every lookup: send them straight to the fallback font.
- Windows + pyserial: opening the USB port with DTR/RTS asserted (the default) may reset
  the board.
- Not tried yet: 64-byte cache lines and code in PSRAM (pioarduino's `custom_sdkconfig`, like
  Waveshare's ESP-IDF sdkconfig), which would speed up the copy.

## Validated versions

pioarduino 55.03.311 (Arduino-ESP32 3.3.11, ESP-IDF 5.5), LVGL 9.3.0.
