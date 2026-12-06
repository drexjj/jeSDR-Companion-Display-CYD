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
#define DEFAULT_ROTATION  1                // 1 landscape, 3 landscape flipped, 0 portrait, 2 portrait flipped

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
#define SERIAL_BAUD       921600   // USB serial speed; tools/jesdr_screen.py uses the same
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
// Arduino IDE: uncomment your board and use the matching file from arduino-ide/.
// #define BOARD_ESP32_32E      // 2.8" ESP32-32E module (E32R28T), ILI9341
// #define BOARD_CYD            // ESP32-2432S028R, single micro-USB, ILI9341
// #define BOARD_CYD2USB        // ESP32-2432S028R, micro-USB + USB-C (ILI9341 or ST7789)
#if !defined(BOARD_ESP32_32E) && !defined(BOARD_CYD) && !defined(BOARD_CYD2USB)
#define BOARD_ESP32_32E
#endif

#if defined(BOARD_CYD2USB)
  #define BOARD_NAME      "ESP32-2432S028R (2 USB)"
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  1     // these panels need color inversion; toggle in SETUP if wrong
  #endif
#elif defined(BOARD_CYD)
  #define BOARD_NAME      "ESP32-2432S028R"
#else
  #define BOARD_NAME      "ESP32-32E 2.8in"
#endif
#ifndef DEFAULT_INVERT
#define DEFAULT_INVERT    0     // a build can set this (the ST7789 ESP32-32E build does)
#endif

// ---- On-board RGB LED (common anode, LOW = on) ---------------------------------------
#if defined(BOARD_CYD) || defined(BOARD_CYD2USB)
  #define LED_R           4
#else
  #define LED_R           22    // ESP32-32E: GPIO 4 drives the audio amplifier instead
#endif
#define LED_G             16
#define LED_B             17
