/*
  jeSDR companion dashboard
  for ESP32 touch display boards, from 2.4" "Cheap Yellow Displays" to the 7" CrowPanel and
  the M5Stack Tab5. The board is chosen in config.h / platformio.ini; pins and drivers for
  each one are in boards.h, the display and touch layer in display_hal.h.

  Main screen, after jeSDR's own:
    header ........ BAND, MODE, frequency (tap a digit = tuning step)
    status line ... step, filter width, lock, link state, UTC + local clock
    S-meter ....... S-units / dBm on receive, power / SWR on transmit
    scope ......... live spectrum + waterfall from jeSDR's TCI IQ stream (tap to tune),
                    or a signal-strength history when TCI is off
    control row ... paged operator controls (RX / DSP / TX / VFO, CW page in CW modes):
                    VOL, IF GAIN, AGC, FILTER, NR, NB, NOTCH, SQL, DRIVE, MIC, COMP,
                    MON, SPLIT, RIT, XIT, WPM. Levels open an adjust panel.
    nav row ....... TUNE -, FREQ (keypad entry), TUNE +, LOCK, SETUP
    web page ...... http://<display-ip>/ : screenshot on request + all SETUP options;
                    screenshots also over USB (tools/jesdr_screen.py)
    macros ........ full-screen macros for CW, RTTY/PSK/JTTY, FT8/FT4/FT2 and the
                    voice keyer (MACRO tile), with STOP and free text
    decoders ...... FT8 / FT4 list from jeSDR's WSJT-X UDP feed (FT8 tile); tap a
                    decode, then ANSWER, to call that station
                    CW decoder on the display itself from the TCI IQ stream (CW DEC tile)
    BAND / MODE ... open picker sheets

  SETUP screen: Wi-Fi network (scan + on-screen keyboard), radio IP, screen rotation,
  touch calibration, colors, waterfall on/off, span, IQ flip, reset. Settings are kept
  in flash (NVS).

  Links to the radio:
    Hamlib rigctld (TCP 4532)  frequency, S-meter, power, SWR, TX state, control
    jeSDR console  (TCP 8081)  jeSDR's own modes (FT8, FT4, FT2, RTTY, PSK...) and
                               registering this display for the FT8 decode feed
    TCI (WebSocket, TCP 50001) IQ samples for the waterfall, handled on CPU core 0

  Libraries: LovyanGFX (lovyan03), XPT2046_Touchscreen (Paul Stoffregen). Nothing else.
  Arduino core for ESP32 3.x (the M5Stack Tab5 needs it).
  At power-up, while the splash shows: tap = reset rotation and open SETUP,
  hold 3 s = touch calibration.
*/

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <nvs.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <SPI.h>
#include <Preferences.h>
#include <math.h>
#include <time.h>
#include "config.h"
#if defined(BOARD_TAB5)
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#endif
#if defined(UI_TAB5)
#include "ui_tab5/hal.h"         // M5Unified / M5GFX
#else
#include "display_hal.h"
#endif
#include "dash_types.h"
#include "shot_page.h"
#include "world_map.h"
#if HAL_KIND == HAL_TAB5
#include <ESP_HostedOTA.h>
#endif

#include "protos.h"   // every function declared, so any part can call any other
#include "core/ui_api.h"   // what the core needs from a screen

// ---- the core: radio links, network, data, settings, web page, updates ----
#include "core/settings.h"
#include "core/logo.h"      // the jeSDR logo for the start-up screen
#include "core/radio.h"
#include "core/helpers.h"
#include "core/rigctld.h"
#include "core/tci.h"
#include "core/cw_decoder.h"
#include "core/hpsdr.h"     // HPSDR P1 radios (Hermes Lite 2...), directly
#include "core/controls.h"
#include "core/console.h"
#include "core/spots.h"
#include "core/bandplan.h"
#include "core/network.h"
#include "core/wsjtx.h"
#include "core/jlog.h"     // jeSDR's logbook
#include "core/macros.h"
#include "core/tx_guard.h"
#include "core/memories.h"
#include "core/ota.h"
#include "core/solar.h"
#include "core/wifi_watchdog.h"
#include "core/web.h"
#include "core/cat.h"     // HPSDR: CAT over the network (rigctld's protocol)
#include "core/app.h"

// ---- the screen: one version per board family, both behind core/ui_api.h ----
#if defined(UI_TAB5)
#include "ui_tab5/app.h"          // M5Stack Tab5: full resolution, on M5Stack's own libraries
#else
#include "ui/theme.h"
#include "ui/layout.h"
#include "ui/text_led.h"
#include "ui/waterfall.h"
#include "ui/main_screen.h"
#include "ui/setup_screens.h"
#include "ui/macros.h"
#include "ui/heard_map.h"
#include "ui/memories.h"
#include "ui/spot_list.h"
#include "ui/logbook.h"
#include "ui/backlight.h"
#include "ui/grayline.h"
#include "ui/conditions.h"
#include "ui/power.h"
#include "ui/radio_audio.h"
#include "ui/knob.h"
#include "ui/touch.h"
#include "ui/scope_extras.h"
#include "ui/screen_memory.h"
#include "ui/ota_screen.h"
#include "ui/screenshot.h"
#include "ui/screens.h"
#include "ui/app.h"
#endif

#if defined(BOARD_TAB5)
// As the Tab5's core is built, every HTTPS session (about 40 KB: the audio link and the logbook
// link stay open) lives in the internal RAM, which Wi-Fi, the sockets and the IQ stream's buffers
// also need: with two sessions open it ran down to a few KB and HTTPS and the console failed.
// The TLS buffers go to the 32 MB PSRAM first instead (what Espressif's MBEDTLS_EXTERNAL_MEM_ALLOC
// option does), set before the first TLS session.
void* tlsCalloc(size_t n, size_t size) {
  return heap_caps_calloc_prefer(n, size, 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}
#endif

void setup() {
#if defined(BOARD_TAB5)
  if (psramFound()) mbedtls_platform_set_calloc_free(tlsCalloc, free);
#endif
  uint32_t maint = coreBegin();
  uiSetup(maint);
}

void loop() {
  coreLoop();
  uiLoop();
}
