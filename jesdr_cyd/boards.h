// ===================== jeSDR companion display: board definitions =====================
// One block per supported board: display driver and pins, touch controller, LED.
// PlatformIO picks the board with -DBOARD_xxx (see platformio.ini); in the Arduino IDE
// uncomment one board in config.h. Pin facts come from the makers' schematics and
// example code, cross-checked against boards that run this kind of firmware today.
//
// What each block defines:
//   BOARD_NAME            shown on the splash and the web page
//   HAL_KIND              HAL_SPI    SPI panel, drawn directly
//                         HAL_RGB    16-bit RGB panel (CrowPanel 7), drawn into a canvas
//                         HAL_QSPI   ST77922 quad-SPI panel (Freenove 3.5"), via a canvas
//                         HAL_TAB5   MIPI-DSI panel of the M5Stack Tab5, via a canvas
//   HAL_LW x HAL_LH       the size the user interface is laid out for, in landscape
//   PANEL_xxx, LCD_xxx    SPI panel driver and pins (HAL_SPI only)
//   LCD_RGB               1 = RGB color order, 0 = BGR (SETUP can swap it at run time)
//   DEFAULT_INVERT        first-boot color inversion (SETUP can change it)
//   TOUCH_xxx             touch controller
//   TOUCH_CAL_REQUIRED    1 = no tested default: ask for the four-tap calibration at first start
//   LED_RGB3 / LED_WS2812 status LED, if the board has one
#pragma once

#define HAL_SPI   1
#define HAL_RGB   2
#define HAL_QSPI  3
#define HAL_TAB5  4

#if !defined(BOARD_ESP32_32E) && !defined(BOARD_CYD) && !defined(BOARD_CYD2USB) && \
    !defined(BOARD_JC2432W328C) && !defined(BOARD_CYD32C) && !defined(BOARD_FNK0103) && \
    !defined(BOARD_CYD35R) && !defined(BOARD_CYD35C) && !defined(BOARD_AWOK) && \
    !defined(BOARD_RLPHANTOM) && !defined(BOARD_FNK0104B) && !defined(BOARD_FNK0104N) && \
    !defined(BOARD_CROWPANEL7) && !defined(BOARD_TAB5)
#define BOARD_ESP32_32E
#endif

// ----------------------------------------------------------------------------------------
#if defined(BOARD_ESP32_32E) || defined(BOARD_CYD) || defined(BOARD_CYD2USB)
  // The original three: 2.8" 240x320, XPT2046 resistive touch on its own SPI bus.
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
  #define HAL_KIND        HAL_SPI
  #if !defined(PANEL_ST7789)
    #define PANEL_ILI9341
  #endif
  #define LCD_SCLK        14
  #define LCD_MOSI        13
  #define LCD_MISO        12
  #define LCD_CS          15
  #define LCD_DC          2
  #define LCD_RST         -1
  #define LCD_BL          21
  #define LCD_SPI_HOST    2         // HSPI
  #define LCD_W           240
  #define LCD_H           320
  #ifndef LCD_RGB
    #if defined(PANEL_ST7789)
      #define LCD_RGB     1         // matches the previous TFT_eSPI ST7789 default
    #else
      #define LCD_RGB     0
    #endif
  #endif
  #define TOUCH_XPT_SEP             // XPT2046 on its own bus: CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36
  #define TOUCH_CAL_REQUIRED 0
  #define LED_RGB3
  #if defined(BOARD_ESP32_32E)
    #define LED_R         22        // ESP32-32E: GPIO 4 drives the audio amplifier instead
  #else
    #define LED_R         4
  #endif
  #define LED_G           16
  #define LED_B           17

// ----------------------------------------------------------------------------------------
  // Tuning knob (rotary encoder) on the extension connectors: P3 has GPIO 35 and 22, CN1 has
  // 22 and 27. A on 35 relies on the encoder module's own pull-up (KY-040 boards have one);
  // the push button on 27 uses the internal pull-up.
  #define KNOB_A          35
  #define KNOB_B          22
  #define KNOB_SW         27
#elif defined(BOARD_JC2432W328C)
  // DIYmalls / Guition JC2432W328C: CYD wiring, ST7789 panel, CST820 capacitive touch.
  #define BOARD_NAME      "JC2432W328C 2.8in cap"
  #define HAL_KIND        HAL_SPI
  #define PANEL_ST7789
  #define LCD_SCLK        14
  #define LCD_MOSI        13
  #define LCD_MISO        12
  #define LCD_CS          15
  #define LCD_DC          2
  #define LCD_RST         -1
  #define LCD_BL          21
  #define LCD_SPI_HOST    2
  #define LCD_W           240
  #define LCD_H           320
  #define LCD_RGB         0
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  0
  #endif
  #define KNOB_A          35        // same extension connectors as the 2.8in CYD
  #define KNOB_B          22
  #define KNOB_SW         27
  #define TOUCH_CST816                // CST816 / CST820 at 0x15
  #define TP_SDA          33
  #define TP_SCL          32
  #define TP_RST          25
  #define TP_INT          -1
  #define TOUCH_CAL_REQUIRED 1
  #define LED_RGB3
  #define LED_R           4
  #define LED_G           16
  #define LED_B           17

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_CYD32C)
  // Sunton ESP32-2432S032C: 3.2" ST7789 IPS, GT911 capacitive touch, backlight on 27.
  #define BOARD_NAME      "ESP32-2432S032C 3.2in"
  #define HAL_KIND        HAL_SPI
  #define PANEL_ST7789
  #define LCD_SCLK        14
  #define LCD_MOSI        13
  #define LCD_MISO        12
  #define LCD_CS          15
  #define LCD_DC          2
  #define LCD_RST         -1
  #define LCD_BL          27
  #define LCD_SPI_HOST    2
  #define LCD_W           240
  #define LCD_H           320
  #define LCD_RGB         0
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  1
  #endif
  #define TOUCH_GT911
  #define TP_SDA          33
  #define TP_SCL          32
  #define TP_RST          25
  #define TP_INT          21
  #define TOUCH_CAL_REQUIRED 1
  #define LED_RGB3
  #define LED_R           4
  #define LED_G           16
  #define LED_B           17

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_FNK0103)
  // Freenove ESP32 Display 3.2" (FNK0103): ST7789, XPT2046 on the display's bus (CS 33).
  #define BOARD_NAME      "Freenove FNK0103 3.2in"
  #define HAL_KIND        HAL_SPI
  #define PANEL_ST7789
  #define LCD_SCLK        14
  #define LCD_MOSI        13
  #define LCD_MISO        12
  #define LCD_CS          15
  #define LCD_DC          2
  #define LCD_RST         -1
  #define LCD_BL          27
  #define LCD_SPI_HOST    2
  #define LCD_W           240
  #define LCD_H           320
  #define LCD_RGB         0
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  1
  #endif
  #define TOUCH_XPT_SHARED
  #define TOUCH_CS        33
  #define TOUCH_CAL_REQUIRED 1
  #define LED_RGB3
  #define LED_R           22        // GPIO 4 is the audio amplifier on this board
  #define LED_G           16
  #define LED_B           17

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_CYD35R) || defined(BOARD_CYD35C)
  // Sunton ESP32-3248S035: 3.5" ST7796 480x320, backlight 27.
  #define HAL_KIND        HAL_SPI
  #define PANEL_ST7796
  #define LCD_SCLK        14
  #define LCD_MOSI        13
  #define LCD_MISO        12
  #define LCD_CS          15
  #define LCD_DC          2
  #define LCD_RST         -1
  #define LCD_BL          27
  #define LCD_SPI_HOST    2
  #define LCD_W           320
  #define LCD_H           480
  #define LCD_RGB         0
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  1
  #endif
  #if defined(BOARD_CYD35C)
    #define BOARD_NAME    "ESP32-3248S035C 3.5in"
    #define TOUCH_GT911
    #define TP_SDA        33
    #define TP_SCL        32
    #define TP_RST        25
    #define TP_INT        21
  #else
    #define BOARD_NAME    "ESP32-3248S035R 3.5in"
    #define TOUCH_XPT_SHARED
    #define TOUCH_CS      33
  #endif
  #define TOUCH_CAL_REQUIRED 1      // no status LED driven on this board (pins unverified)

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_AWOK)
  // AWOK 2.4" (ESP32 Marauder v6.1 layout): ILI9341 on VSPI, XPT2046 on the same bus (CS 21).
  #define BOARD_NAME      "AWOK 2.4in"
  #define HAL_KIND        HAL_SPI
  #define PANEL_ILI9341
  #define LCD_SCLK        18
  #define LCD_MOSI        23
  #define LCD_MISO        19
  #define LCD_CS          17
  #define LCD_DC          16
  #define LCD_RST         5
  #define LCD_BL          32
  #define LCD_SPI_HOST    3         // VSPI
  #define LCD_W           240
  #define LCD_H           320
  #define LCD_RGB         0
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  0
  #endif
  #define TOUCH_XPT_SHARED
  #define TOUCH_CS        21
  #define TOUCH_CAL_REQUIRED 1

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_RLPHANTOM)
  // RL Phantom 2.4" (Sunton ESP32-2432S024R): CYD wiring, ILI9341 (RGB order),
  // XPT2046 on the display's bus (CS 33), backlight on 27.
  #define BOARD_NAME      "RL Phantom 2.4in"
  #define HAL_KIND        HAL_SPI
  #define PANEL_ILI9341
  #define LCD_SCLK        14
  #define LCD_MOSI        13
  #define LCD_MISO        12
  #define LCD_CS          15
  #define LCD_DC          2
  #define LCD_RST         -1
  #define LCD_BL          27
  #define LCD_SPI_HOST    2
  #define LCD_W           240
  #define LCD_H           320
  #define LCD_RGB         1
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  0
  #endif
  #define TOUCH_XPT_SHARED
  #define TOUCH_CS        33
  #define TOUCH_CAL_REQUIRED 1
  #define LED_RGB3
  #define LED_R           4
  #define LED_G           16
  #define LED_B           17

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_FNK0104B)
  // Freenove ESP32-S3 Display 2.8" (FNK0104B; LCDwiki ES3C28P is the same board):
  // ILI9341 on SPI 12/11/13, CS 10, DC 46, backlight 45; FT6336 touch on I2C 16/15, reset 18.
  #define BOARD_NAME      "Freenove S3 2.8in"
  #define HAL_KIND        HAL_SPI
  #define PANEL_ILI9341
  #define LCD_SCLK        12
  #define LCD_MOSI        11
  #define LCD_MISO        13
  #define LCD_CS          10
  #define LCD_DC          46
  #define LCD_RST         -1
  #define LCD_BL          45
  #define LCD_SPI_HOST    2
  #define LCD_W           240
  #define LCD_H           320
  #define LCD_RGB         0
  #ifndef DEFAULT_INVERT
  #define DEFAULT_INVERT  1
  #endif
  #define TOUCH_FT6336
  #define TP_SDA          16
  #define TP_SCL          15
  #define TP_RST          18
  #define TP_INT          17
  #define TOUCH_CAL_REQUIRED 1
  #define LED_WS2812
  #define LED_PIN         42

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_FNK0104N)
  // Freenove ESP32-S3 Display 3.5" (FNK0104N; LCDwiki ES3C35P): ST77922 320x480 on
  // quad SPI (CLK 12, D0 11, D1 13, D2 14, D3 9, CS 10), backlight 41. Touch is built
  // into the ST77922: I2C 38/39 at 0x55, reset 48, interrupt 47.
  #define BOARD_NAME      "Freenove S3 3.5in"
  #define HAL_KIND        HAL_QSPI
  #define HAL_LW          480
  #define HAL_LH          320
  #define TOUCH_CAL_REQUIRED 1
  #define LED_WS2812
  #define LED_PIN         40

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_CROWPANEL7)
  // Elecrow CrowPanel Advance 7.0" HMI (ESP32-S3-N16R8): 800x480 RGB panel, GT911 touch
  // and an STC8H1K28 helper (backlight) on I2C 15/16. The interface is laid out at
  // 400x240 and shown at twice the size.
  #define BOARD_NAME      "CrowPanel Advance 7in"
  #define HAL_KIND        HAL_RGB
  #define HAL_LW          400
  #define HAL_LH          240
  #define TOUCH_CAL_REQUIRED 1

// ----------------------------------------------------------------------------------------
#elif defined(BOARD_TAB5)
  // M5Stack Tab5 (ESP32-P4, Wi-Fi through its ESP32-C6): 720x1280 MIPI-DSI panel used in
  // landscape at its full 1280x720, by its own screen code (ui_tab5/) on M5Unified and M5GFX.
  #define BOARD_NAME      "M5Stack Tab5"
  #define HAL_KIND        HAL_TAB5
  #ifndef UI_TAB5
  #define UI_TAB5         1
  #endif
  #define HAL_LW          1280
  #define HAL_LH          720
  #define TOUCH_CAL_REQUIRED 0
  #define HAL_AUDIO_TAB5  1         // ES8388 speaker + ES7210 microphones (web_audio.h)
  // Tuning knob (KY-040) on the side ExtPort1 terminal block: CLK G49, DT G50, SW G1, + to 3V3
  #define KNOB_A          49
  #define KNOB_B          50
  #define KNOB_SW         1
#endif

// ----------------------------------------------------------------------------------------
#ifndef DEFAULT_INVERT
#define DEFAULT_INVERT    0
#endif
#if HAL_KIND == HAL_SPI
  #define HAL_LW          LCD_H     // landscape: the panel's long side across
  #define HAL_LH          LCD_W
  #define HAL_PANEL_OPTS  1         // invert / red-blue swap apply to this panel
#else
  #define HAL_PANEL_OPTS  0
#endif
#if defined(TOUCH_XPT_SEP) || defined(TOUCH_XPT_SHARED)
  #define TOUCH_RESISTIVE 1
#else
  #define TOUCH_RESISTIVE 0
#endif
#define HAL_MAXW          (HAL_LW > HAL_LH ? HAL_LW : HAL_LH)

// Boards without known free pins: the knob's pins are set on the web page.
#ifndef KNOB_A
#define KNOB_A -1
#define KNOB_B -1
#define KNOB_SW -1
#endif
