// TFT_eSPI setup for ILI9341 boards: ESP32-32E module, ESP32-2432S028R (micro-USB),
// and the two-port ESP32-2432S028R with an ILI9341 panel.
// Arduino IDE only: copy this file over Arduino/libraries/TFT_eSPI/User_Setup.h
// and set your board in config.h. (PlatformIO users don't need it.)
// Color inversion is a setting on the device (SETUP > Invert colors).

#define ILI9341_2_DRIVER       // try ILI9341_DRIVER if the picture is garbled

#define TFT_WIDTH  240
#define TFT_HEIGHT 320

#define TFT_MISO 12
#define TFT_MOSI 13
#define TFT_SCLK 14
#define TFT_CS   15
#define TFT_DC    2
#define TFT_RST  -1            // tied to the ESP32 EN/reset line
#define TFT_BL   21
#define TFT_BACKLIGHT_ON HIGH

#define USE_HSPI_PORT          // display on HSPI, touch on VSPI

// #define TFT_RGB_ORDER TFT_BGR  // uncomment if red and blue are swapped

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_GFXFF
#define SMOOTH_FONT

#define SPI_FREQUENCY       40000000
#define SPI_READ_FREQUENCY  16000000
#define SPI_TOUCH_FREQUENCY  2500000
