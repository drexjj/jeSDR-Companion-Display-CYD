// ===================== jeSDR CYD dashboard: build-time settings =====================
#pragma once

// ---- Firmware version (set by the build: GitHub Actions passes the release tag) ----
#ifndef FW_VERSION
#define FW_VERSION        "dev"
#endif

// ---- First-boot defaults --------------------------------------------------------
// Wi-Fi, the radio's IP address and the screen rotation can all be set on the
// display itself (SETUP tile). Values saved there override these defaults.
#define WIFI_SSID         "your-wifi-ssid"
#define WIFI_PASS         "your-wifi-password"
#define RIG_HOST          "192.168.1.50"   // IP address of the sBitx running jeSDR
#if defined(UI_TAB5)
#define DEFAULT_ROTATION  3                // the Tab5's own screen: landscape flipped, unless changed in SETUP
#else
#define DEFAULT_ROTATION  1                // 1 landscape, 3 landscape flipped, 0 portrait, 2 portrait flipped
#endif

// ---- jeSDR network ports ----------------------------------------------------------
#define RIG_PORT          4532     // Hamlib rigctld: frequency, mode, meters, control
#define TCI_PORT          50001    // TCI: IQ stream for the waterfall
#define CONSOLE_PORT      8081     // jeSDR console: FT8 / FT4 / FT2 and other jeSDR modes

// ---- Behavior ----------------------------------------------------------------------
#define DEMO_MODE         0        // 1 = simulated radio and waterfall, no Wi-Fi needed
#define POLL_MS           120      // rigctld polling interval
#define TX_MAX_WATTS      40       // full scale of the power meter while transmitting

// ---- FT8 / FT4 decodes from jeSDR (WSJT-X UDP) ------------------------------------
// The display adds itself to jeSDR's list (AUTO_WSJTX_FEED). To do it by hand instead:
// jeSDR > More > Logging programs > WSJT-X UDP: <display-ip>:2237
#define WSJTX_UDP_PORT    2237     // WSJT-X default
#define WSJTX_MULTICAST   ""       // e.g. "224.0.0.1" if jeSDR sends to a multicast group
#define AUTO_WSJTX_FEED   1        // 1 = add this display to jeSDR's WSJTX_UDP list automatically (append only)

// ---- Screenshots -------------------------------------------------------------------
#ifndef SERIAL_BAUD
#define SERIAL_BAUD       921600   // USB serial speed; tools/jesdr_screen.py uses the same
#endif
#define SCREEN_WEB        1        // 1 = web page at http://<display-ip>/ (screenshots + settings)
#define WEB_PASSWORD      ""       // set e.g. "secret" to require user admin / this password

// ---- Waterfall ----------------------------------------------------------------------
#define WF_LINE_MS        70       // time between waterfall lines (smaller = faster scroll)
#define WF_RANGE_DB       45       // color range above the noise floor
#define IQ_SAMPLE_RATE    48000    // requested TCI IQ rate (48 kHz covers +/-24 kHz)

// ---- Clock ----------------------------------------------------------------------------
#define LOCAL_TZ          "CST6CDT,M3.2.0,M11.1.0"   // POSIX TZ string for the local clock
#define NTP_SERVER        "pool.ntp.org"

// ---- Touch defaults (raw XPT2046 values, landscape) ---------------------------------
// Only used until you run SETUP > Calibrate touch (or hold the screen for 3 s at
// power-up). The on-screen calibration is saved and replaces these values.
// Boards that have no tested default (the newer ones) ask for the four-tap
// calibration on their first start instead.
#define TOUCH_DEBUG       0
#define TS_MINX           200
#define TS_MAXX           3700
#define TS_MINY           240
#define TS_MAXY           3800
#define TS_MIN_Z          300
#define TOUCH_FLIP_X      0
#define TOUCH_FLIP_Y      0

// ---- Board ----------------------------------------------------------------------------
// PlatformIO sets the board per environment (platformio.ini), nothing to do here.
// Arduino IDE: uncomment ONE board below (pins and drivers for each are in boards.h).
// #define BOARD_ESP32_32E      // 2.8" ESP32-32E module (E32R28T), ILI9341 (add PANEL_ST7789 for E32R28T-1)
// #define BOARD_CYD            // ESP32-2432S028R, single micro-USB, ILI9341
// #define BOARD_CYD2USB        // ESP32-2432S028R, micro-USB + USB-C (ILI9341, or add PANEL_ST7789)
// #define BOARD_JC2432W328C    // DIYmalls / Guition 2.8" capacitive CYD (ST7789, CST820 touch)
// #define BOARD_CYD32C         // Sunton ESP32-2432S032C 3.2" capacitive (ST7789, GT911 touch)
// #define BOARD_FNK0103        // Freenove 3.2" ESP32 display FNK0103 (ST7789, resistive)
// #define BOARD_CYD35R         // Sunton ESP32-3248S035R 3.5" resistive (ST7796, 480x320)
// #define BOARD_CYD35C         // Sunton ESP32-3248S035C 3.5" capacitive (ST7796, GT911 touch)
// #define BOARD_AWOK           // AWOK 2.4" (ESP32 Marauder v6.1 style, ILI9341)
// #define BOARD_RLPHANTOM      // RL Phantom 2.4" (Sunton ESP32-2432S024R, ILI9341, resistive)
// #define BOARD_FNK0104B       // Freenove ESP32-S3 Display 2.8" FNK0104B (ILI9341, FT6336 touch)
// #define BOARD_FNK0104N       // Freenove ESP32-S3 Display 3.5" FNK0104N (ST77922 QSPI)
// #define BOARD_CROWPANEL7     // Elecrow CrowPanel Advance 7.0" (ESP32-S3, 800x480 RGB, GT911)
// #define BOARD_TAB5           // M5Stack Tab5 (ESP32-P4, 1280x720 MIPI-DSI)
#include "boards.h"

// ---- Over-the-air updates -------------------------------------------------------------
// The display checks OTA_BASE/version.json and installs OTA_BASE/jesdr-cyd-<env>-ota.bin,
// which the GitHub Actions workflow publishes with the web flasher. PlatformIO passes the
// environment name; Arduino IDE builds have none and update over USB only.
#ifndef PIOENV
#define PIOENV ""
#endif
#define OTA_BASE "https://drexjj.github.io/jeSDR-Companion-Display-CYD/firmware/"
