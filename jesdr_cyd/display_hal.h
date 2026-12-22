// ===================== jeSDR companion display: display, touch and LED drivers =====================
// One small layer between the user interface and the hardware, so the same screens run on
// every board in boards.h:
//
//   tft                  what the interface draws on (LovyanGFX API, TFT_eSPI style)
//   halBegin()           power up the panel, backlight, touch and status LED
//   halSetRotation(r)    0..3, the same numbers as before (1 = landscape)
//   halSetPanelOpts()    color inversion and red/blue swap (SPI panels)
//   halTouchRaw(x, y)    raw touch reading while pressed (controller units)
//   halTouchGuess()      best-guess raw -> landscape mapping before a calibration exists
//   halLed(r, g, b)      status LED
//
// SPI panels (the 2.4" to 3.5" boards) are drawn on directly. The CrowPanel 7" (RGB),
// the Tab5 (MIPI-DSI) and the Freenove 3.5" (ST77922 on quad SPI) draw into a canvas the
// size of the interface; a background task copies the rows that changed to the panel,
// doubled in size where the panel is larger.
#pragma once
#include <LovyanGFX.hpp>
#include "config.h"

#if defined(TOUCH_XPT_SEP)
  #include <SPI.h>
  #include <XPT2046_Touchscreen.h>
#endif
#if HAL_KIND == HAL_RGB
  #include <esp_lcd_panel_rgb.h>
  #include <esp_lcd_panel_ops.h>
#endif
#if HAL_KIND == HAL_QSPI
  #include <driver/spi_master.h>
#endif
#include <esp_heap_caps.h>

// ============================================================================
// SPI panels
// ============================================================================
#if HAL_KIND == HAL_SPI

class HalLcd : public lgfx::LGFX_Device {
public:
#if defined(PANEL_ST7789)
  lgfx::Panel_ST7789 panel;
#elif defined(PANEL_ST7796)
  lgfx::Panel_ST7796 panel;
#else
  lgfx::Panel_ILI9341_2 panel;     // same init and scan direction as TFT_eSPI's ILI9341 drivers
#endif
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;
#if defined(TOUCH_XPT_SHARED)
  lgfx::Touch_XPT2046 touch;
#elif defined(TOUCH_GT911)
  lgfx::Touch_GT911 touch;
#elif defined(TOUCH_FT6336)
  lgfx::Touch_FT5x06 touch;
#elif defined(TOUCH_CST816)
  lgfx::Touch_CST816S touch;
#endif

  HalLcd() {
    {
      auto c = bus.config();
      c.spi_host = (LCD_SPI_HOST == 3) ? SPI3_HOST : SPI2_HOST;
      c.spi_mode = 0;
      c.freq_write = 40000000;
      c.freq_read = 16000000;
      c.spi_3wire = false;
      c.use_lock = true;
      c.dma_channel = SPI_DMA_CH_AUTO;
      c.pin_sclk = LCD_SCLK;
      c.pin_mosi = LCD_MOSI;
      c.pin_miso = LCD_MISO;
      c.pin_dc = LCD_DC;
      bus.config(c);
      panel.setBus(&bus);
    }
    {
      auto c = panel.config();
      c.pin_cs = LCD_CS;
      c.pin_rst = LCD_RST;
      c.pin_busy = -1;
      c.memory_width = c.panel_width = LCD_W;
      c.memory_height = c.panel_height = LCD_H;
      c.offset_x = 0;
      c.offset_y = 0;
      c.offset_rotation = 0;
      c.readable = true;
      c.invert = false;              // inversion is applied from the saved setting
      c.rgb_order = LCD_RGB;
      c.dlen_16bit = false;
#if defined(TOUCH_XPT_SHARED)
      c.bus_shared = true;
#else
      c.bus_shared = false;
#endif
      panel.config(c);
    }
    {
      auto c = light.config();
      c.pin_bl = LCD_BL;
      c.invert = false;
      c.freq = 12000;
      c.pwm_channel = 7;
      light.config(c);
      panel.setLight(&light);
    }
#if defined(TOUCH_XPT_SHARED)
    {
      auto c = touch.config();
      c.x_min = 0; c.x_max = 4095; c.y_min = 0; c.y_max = 4095;
      c.pin_int = -1;
      c.bus_shared = true;
      c.offset_rotation = 0;
      c.spi_host = (LCD_SPI_HOST == 3) ? SPI3_HOST : SPI2_HOST;
      c.freq = 2500000;
      c.pin_sclk = LCD_SCLK;
      c.pin_mosi = LCD_MOSI;
      c.pin_miso = LCD_MISO;
      c.pin_cs = TOUCH_CS;
      touch.config(c);
      panel.setTouch(&touch);
    }
#elif defined(TOUCH_GT911) || defined(TOUCH_FT6336) || defined(TOUCH_CST816)
    {
      auto c = touch.config();
      c.x_min = 0; c.x_max = LCD_W - 1; c.y_min = 0; c.y_max = LCD_H - 1;
      c.pin_int = -1;                  // polled
      c.pin_rst = TP_RST;
      c.bus_shared = false;
      c.offset_rotation = 0;
      c.i2c_port = 0;
      c.pin_sda = TP_SDA;
      c.pin_scl = TP_SCL;
      c.freq = 400000;
  #if defined(TOUCH_GT911)
      c.i2c_addr = 0x5D;               // the driver tries 0x14 as well
  #elif defined(TOUCH_FT6336)
      c.i2c_addr = 0x38;
  #else
      c.i2c_addr = 0x15;
  #endif
      touch.config(c);
      panel.setTouch(&touch);
    }
#endif
    setPanel(&panel);
  }
};

HalLcd lcd;
lgfx::LovyanGFX& tft = lcd;

// LovyanGFX rotation numbers that send the same MADCTL as the TFT_eSPI drivers did, so
// existing boards keep their orientation (and their saved touch calibration).
uint8_t halPanelRot(uint8_t r) {
#if defined(PANEL_ILI9341)
  static const uint8_t MAP[4] = {6, 5, 4, 7};
  return MAP[r & 3];
#else
  return r & 3;
#endif
}

// ============================================================================
// Canvas boards
// ============================================================================
#else

lgfx::LGFX_Sprite canvas;
lgfx::LovyanGFX& tft = canvas;
volatile bool halReady = false;

#if HAL_KIND == HAL_RGB
// ----- Elecrow CrowPanel Advance 7.0": 800x480 RGB565 panel through ESP-IDF's RGB driver -----
// Pins and timing from Elecrow's documentation for the ADVANCE board (not the plain HMI 7.0).
// The pixel clock tops out between 16 and 18 MHz on this glass; 16 MHz is steady. Bounce
// buffers in internal RAM keep the picture still while the CPU writes to PSRAM.
static esp_lcd_panel_handle_t rgbPanel = nullptr;
static uint16_t* halBand = nullptr;
static const int RGB_W = 800, RGB_H = 480, STC8_ADDR = 0x30;
lgfx::Touch_GT911 gt;

static void stc8(uint8_t cmd) { lgfx::i2c::transactionWrite(0, STC8_ADDR, &cmd, 1, 100000); }

bool halPanelBegin() {
  esp_lcd_rgb_panel_config_t c;
  memset(&c, 0, sizeof c);
  c.clk_src = LCD_CLK_SRC_PLL160M;
  c.timings.pclk_hz = 16000000;
  c.timings.h_res = RGB_W;
  c.timings.v_res = RGB_H;
  c.timings.hsync_pulse_width = 4;
  c.timings.hsync_back_porch = 8;
  c.timings.hsync_front_porch = 8;
  c.timings.vsync_pulse_width = 4;
  c.timings.vsync_back_porch = 8;
  c.timings.vsync_front_porch = 8;
  c.timings.flags.hsync_idle_low = 0;
  c.timings.flags.vsync_idle_low = 0;
  c.timings.flags.de_idle_high = 0;
  c.timings.flags.pclk_active_neg = 1;
  c.timings.flags.pclk_idle_high = 0;
  c.data_width = 16;
  c.bits_per_pixel = 16;
  c.num_fbs = 1;
  c.bounce_buffer_size_px = RGB_W * 10;
  c.dma_burst_size = 64;
  c.hsync_gpio_num = 40;
  c.vsync_gpio_num = 41;
  c.de_gpio_num = 42;
  c.pclk_gpio_num = 39;
  c.disp_gpio_num = -1;
  static const int DATA[16] = {21, 47, 48, 45, 38,          // B0..B4
                               9, 10, 11, 12, 13, 14,       // G0..G5
                               7, 17, 18, 3, 46};           // R0..R4
  for (int i = 0; i < 16; i++) c.data_gpio_nums[i] = DATA[i];
  c.flags.fb_in_psram = 1;
  if (esp_lcd_new_rgb_panel(&c, &rgbPanel) != ESP_OK) return false;
  esp_lcd_panel_reset(rgbPanel);
  esp_lcd_panel_init(rgbPanel);
  halBand = (uint16_t*)heap_caps_malloc(RGB_W * 16 * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return halBand != nullptr;
}

// rows y0..y1 of the 400x240 canvas, doubled, 8 canvas rows at a time
void halPanelPush(const uint16_t* fb, int y0, int y1) {
  for (int y = y0; y < y1; y += 8) {
    int n = min(8, y1 - y);
    for (int r = 0; r < n; r++) {
      const uint16_t* s = fb + (y + r) * HAL_LW;
      uint16_t* d = halBand + (2 * r) * RGB_W;
      for (int x = 0; x < HAL_LW; x++) {
        uint16_t c = (uint16_t)((s[x] << 8) | (s[x] >> 8));   // canvas stores big-endian
        d[2 * x] = c; d[2 * x + 1] = c;
      }
      memcpy(d + RGB_W, d, RGB_W * sizeof(uint16_t));
    }
    esp_lcd_panel_draw_bitmap(rgbPanel, 0, 2 * y, RGB_W, 2 * (y + n), halBand);
  }
}

void halTouchPanelBegin() {
  // GT911 and the STC8 backlight helper share I2C 15/16. The touch chip answers only after
  // the helper is told to wake it and its INT line (GPIO 1) is pulsed low.
  lgfx::i2c::init(0, 15, 16);
  stc8(0);                                    // backlight: 0 = brightest on this helper
  for (int attempt = 0; attempt < 6; attempt++) {
    uint8_t reg[2] = {0x81, 0x40}, id[4] = {0};
    if (lgfx::i2c::transactionWriteRead(0, 0x5D, reg, 2, id, 3, 100000).has_value() && id[0] == '9') break;
    if (lgfx::i2c::transactionWriteRead(0, 0x14, reg, 2, id, 3, 100000).has_value() && id[0] == '9') break;
    stc8(250);                                // touch wake
    pinMode(1, OUTPUT); digitalWrite(1, LOW); delay(120);
    pinMode(1, INPUT); delay(100);
  }
  auto c = gt.config();
  c.i2c_port = 0;
  c.pin_sda = 15;
  c.pin_scl = 16;
  c.pin_int = -1;
  c.pin_rst = -1;
  c.freq = 100000;
  c.i2c_addr = 0x5D;
  c.x_min = 0; c.x_max = RGB_W - 1; c.y_min = 0; c.y_max = RGB_H - 1;
  c.bus_shared = false;
  gt.config(c);
  gt.init();
}

bool halTouchPanelRaw(int& x, int& y) {
  lgfx::touch_point_t tp;
  if (!gt.getTouchRaw(&tp, 1)) return false;
  x = tp.x; y = tp.y;
  return true;
}

#elif HAL_KIND == HAL_QSPI
// ----- Freenove ESP32-S3 3.5" (FNK0104N): ST77922 320x480 on quad SPI -----
// Commands go out on one lane (0x02, register << 8), pixels on four (0x32, 0x3C << 8) after
// a bare 0x2C. The register list is Freenove's power-up sequence for this glass. The panel
// is portrait; the landscape canvas is turned a quarter turn on the way out.
static spi_device_handle_t qspi;
static uint16_t* halBand = nullptr;
static const int QW = 320, QH = 480, Q_BL = 41;

static void qReg(uint8_t reg, const uint8_t* data, size_t len) {
  spi_transaction_t t;
  memset(&t, 0, sizeof t);
  t.cmd = 0x02;
  t.addr = (uint32_t)reg << 8;
  t.tx_buffer = len ? data : nullptr;
  t.length = len * 8;
  spi_device_polling_transmit(qspi, &t);
}

static void qWindow(int x0, int y0, int x1, int y1) {
  const uint8_t xs[4] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
  const uint8_t ys[4] = {(uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1};
  qReg(0x2A, xs, 4);
  qReg(0x2B, ys, 4);
}

static void qPixels(const uint16_t* px, size_t count) {
  qReg(0x2C, nullptr, 0);
  while (count) {
    size_t n = count > 8192 ? 8192 : count;
    spi_transaction_ext_t t;
    memset(&t, 0, sizeof t);
    t.base.flags = SPI_TRANS_MODE_QIO;
    t.base.cmd = 0x32;
    t.base.addr = 0x3C << 8;
    t.base.tx_buffer = px;
    t.base.length = n * 16;
    spi_device_polling_transmit(qspi, (spi_transaction_t*)&t);
    px += n;
    count -= n;
  }
}

static const uint8_t ST77922_INIT[] = {
  // reg, length, delay ms, data...
  0xF1, 1, 0, 0x00,
  0x60, 3, 0, 0x00, 0x00, 0x00,
  0x65, 1, 0, 0x80,
  0x79, 1, 0, 0x06,
  0x7B, 3, 0, 0x00, 0x08, 0x08,
  0x80, 11, 0, 0x55, 0x62, 0x2F, 0x17, 0xF0, 0x52, 0x70, 0xD2, 0x52, 0x62, 0xEA,
  0x81, 4, 0, 0x26, 0x52, 0x72, 0x27,
  0x84, 2, 0, 0x92, 0x25,
  0x87, 6, 0, 0x10, 0x10, 0x58, 0x00, 0x02, 0x3A,
  0x88, 15, 0, 0x00, 0x00, 0x2C, 0x10, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x06,
  0x89, 3, 0, 0x00, 0x00, 0x00,
  0x8A, 11, 0, 0x13, 0x00, 0x2C, 0x00, 0x00, 0x2C, 0x10, 0x10, 0x00, 0x3E, 0x19,
  0x8B, 9, 0, 0x15, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x97, 0x8E,
  0x8C, 13, 0, 0x1D, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x50, 0x0F, 0x01, 0xC5, 0x12, 0x09,
  0x8D, 1, 0, 0x0C,
  0x8E, 6, 0, 0x33, 0x01, 0x0C, 0x13, 0x01, 0x01,
  0xB3, 2, 0, 0x00, 0x30,
  0xF1, 1, 0, 0x00,
  0x71, 1, 0, 0xD0,
  0x66, 2, 0, 0x02, 0x3F,
  0xBE, 3, 0, 0x26, 0x00, 0x9D,
  0x70, 12, 0, 0x01, 0xA0, 0x11, 0x40, 0xE0, 0x00, 0x11, 0x69, 0x11, 0x00, 0x00, 0x1A,
  0x90, 9, 0, 0x04, 0x04, 0x55, 0x74, 0x00, 0x40, 0x43, 0x27, 0x27,
  0x91, 9, 0, 0x04, 0x04, 0x55, 0x75, 0x00, 0x40, 0x42, 0x27, 0x27,
  0x92, 10, 0, 0x04, 0x44, 0x55, 0xC0, 0x06, 0x00, 0x07, 0x05, 0x90, 0x27,
  0x93, 10, 0, 0x04, 0x43, 0x11, 0x00, 0x00, 0x00, 0x00, 0x05, 0x90, 0x27,
  0x94, 6, 0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x95, 5, 0, 0x96, 0x16, 0x00, 0x00, 0xFF,
  0x96, 12, 0, 0x44, 0x53, 0x03, 0x12, 0x23, 0x24, 0x06, 0x05, 0x94, 0x27, 0x00, 0x44,
  0x97, 12, 0, 0x44, 0x53, 0x47, 0x56, 0x20, 0x20, 0x02, 0x01, 0x94, 0x27, 0x00, 0x44,
  0xBA, 5, 0, 0x55, 0x94, 0x2D, 0x94, 0x27,
  0x9A, 7, 0, 0x40, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00,
  0x9B, 7, 0, 0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00,
  0x9C, 13, 0, 0x5C, 0x12, 0x00, 0x00, 0x10, 0x12, 0x00, 0x00, 0x10, 0x02, 0x00, 0x00, 0x00,
  0x9D, 8, 0, 0x8A, 0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01,
  0x9E, 7, 0, 0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01,
  0xB4, 12, 0, 0x1D, 0x1C, 0x1E, 0x0B, 0x14, 0x02, 0x13, 0x09, 0x1E, 0x00, 0x1E, 0x10,
  0xB5, 12, 0, 0x1D, 0x1C, 0x1E, 0x0A, 0x15, 0x03, 0x11, 0x08, 0x1E, 0x01, 0x1E, 0x12,
  0xB6, 7, 0, 0x77, 0x77, 0x00, 0x0A, 0xFF, 0x0A, 0xFF,
  0x86, 14, 0, 0xCD, 0x04, 0xB1, 0x02, 0x58, 0x12, 0x58, 0x0C, 0x13, 0x01, 0xA5, 0x00, 0xA5, 0xA5,
  0xB7, 16, 0, 0x07, 0x0A, 0x0E, 0x06, 0x05, 0x03, 0x2B, 0x03, 0x03, 0x42, 0x07, 0x10, 0x10, 0x2E, 0x3F, 0x0D,
  0xB8, 16, 0, 0x07, 0x0A, 0x0D, 0x05, 0x05, 0x02, 0x2B, 0x02, 0x03, 0x42, 0x06, 0x10, 0x0F, 0x2E, 0x3F, 0x0D,
  0xB9, 2, 0, 0x23, 0x23,
  0xBF, 6, 0, 0x10, 0x14, 0x14, 0x0B, 0x0B, 0x0B,
  0xF2, 1, 0, 0x00,
  0x73, 5, 0, 0x04, 0xDA, 0x12, 0x54, 0x47,
  0x77, 5, 0, 0x6B, 0x5B, 0xFD, 0xC3, 0xC5,
  0x7A, 2, 0, 0x15, 0x27,
  0x7B, 2, 0, 0x04, 0x57,
  0x7E, 2, 0, 0x01, 0x0E,
  0xBF, 1, 0, 0x36,
  0xE3, 2, 0, 0x40, 0x40,
  0xF0, 1, 0, 0x00,
  0xD0, 1, 0, 0x00,
  0x2A, 4, 0, 0x00, 0x00, 0x01, 0x3F,
  0x2B, 4, 0, 0x00, 0x00, 0x01, 0xDF,
  0x21, 0, 0,
  0x11, 0, 120,
  0x29, 0, 0,
  0x2C, 0, 0,
  0x3A, 1, 0, 0x01,
  0x36, 1, 0, 0x00,
  0x35, 1, 20, 0x01,
};

bool halPanelBegin() {
  pinMode(Q_BL, OUTPUT);
  digitalWrite(Q_BL, LOW);
  spi_bus_config_t b;
  memset(&b, 0, sizeof b);
  b.data0_io_num = 11;
  b.data1_io_num = 13;
  b.sclk_io_num = 12;
  b.data2_io_num = 14;
  b.data3_io_num = 9;
  b.data4_io_num = b.data5_io_num = b.data6_io_num = b.data7_io_num = -1;
  b.max_transfer_sz = 8192 * 2 + 16;
  b.flags = SPICOMMON_BUSFLAG_MASTER | SPICOMMON_BUSFLAG_QUAD;
  if (spi_bus_initialize(SPI2_HOST, &b, SPI_DMA_CH_AUTO) != ESP_OK) return false;
  spi_device_interface_config_t d;
  memset(&d, 0, sizeof d);
  d.command_bits = 8;
  d.address_bits = 24;
  d.mode = 0;
  d.clock_speed_hz = 80000000;
  d.spics_io_num = 10;
  d.flags = SPI_DEVICE_HALFDUPLEX;
  d.queue_size = 4;
  if (spi_bus_add_device(SPI2_HOST, &d, &qspi) != ESP_OK) return false;
  for (size_t i = 0; i < sizeof ST77922_INIT;) {
    uint8_t reg = ST77922_INIT[i], len = ST77922_INIT[i + 1], ms = ST77922_INIT[i + 2];
    qReg(reg, &ST77922_INIT[i + 3], len);
    if (ms) delay(ms);
    i += 3 + len;
  }
  halBand = (uint16_t*)heap_caps_malloc(8 * QH * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!halBand) return false;
  for (int i = 0; i < 8 * QH; i++) halBand[i] = 0;
  for (int x = 0; x < QW; x += 8) { qWindow(x, 0, x + 7, QH - 1); qPixels(halBand, 8 * QH); }
  digitalWrite(Q_BL, HIGH);
  return true;
}

// landscape canvas row ly -> panel column 319 - ly, canvas column lx -> panel row lx
void halPanelPush(const uint16_t* fb, int y0, int y1) {
  for (int y = y0; y < y1; y += 8) {
    int n = min(8, y1 - y);
    int px0 = QW - (y + n);
    for (int py = 0; py < QH; py++) {
      uint16_t* d = halBand + py * n;
      for (int k = 0; k < n; k++) d[k] = fb[(QW - 1 - (px0 + k)) * HAL_LW + py];
    }
    qWindow(px0, 0, px0 + n - 1, QH - 1);
    qPixels(halBand, (size_t)n * QH);
  }
}

// touch is part of the ST77922: I2C 38/39 at 0x55, reset 48, interrupt 47
static bool qtDown = false;
static int qtX = 0, qtY = 0;
static uint32_t qtLast = 0;
// The interrupt line tells when the finger lifts: some of these chips keep the last report
// marked valid after the finger has gone, so the registers alone can leave a touch stuck down.
static volatile uint32_t qtIntAt = 0, qtIntCount = 0;
// The report block must be read whole (7 bytes for each of the chip's touch points, 5 on this
// board) on every poll: reading only the first point leaves the chip stuck on its first report.
static uint8_t qtMaxPts = 5;
static void IRAM_ATTR qtIsr() { qtIntAt = millis(); qtIntCount++; }

static bool qtRead(uint16_t reg, uint8_t* buf, size_t n) {
  uint8_t r[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
  return lgfx::i2c::transactionWriteRead(0, 0x55, r, 2, buf, n, 400000).has_value();
}

void halTouchPanelBegin() {
  lgfx::i2c::init(0, 38, 39);
  pinMode(48, OUTPUT);
  digitalWrite(48, LOW); delay(100);
  digitalWrite(48, HIGH); delay(100);
  uint8_t st = 0xFF;
  for (int i = 0; i < 50 && (st & 0x0F); i++) { if (!qtRead(0x0001, &st, 1)) break; delay(10); }
  uint8_t mx = 0;
  if (qtRead(0x0009, &mx, 1) && mx >= 1 && mx <= 10) qtMaxPts = mx;
  Serial.printf("[tp] ST77922 touch: %d points\n", qtMaxPts);
  pinMode(47, INPUT_PULLUP);
  attachInterrupt(47, qtIsr, FALLING);
}

bool halTouchPanelRaw(int& x, int& y) {
  static int logPresses = 0, logLines = 0;       // the first presses, byte by byte, to the log
  uint8_t info = 0, blk[70] = {0};
  const uint8_t* p = blk;                         // the slot used (the first valid one)
  bool okInfo = qtRead(0x0010, &info, 1), fresh = false;
  bool wasDown = qtDown;
  if (okInfo && (info & 0x08)) {
    if (qtRead(0x0014, blk, 7 * qtMaxPts)) {      // every slot, in one transfer
      fresh = true;
      qtDown = false;
      for (int i = 0; i < qtMaxPts; i++)
        if (blk[7 * i] & 0x80) { p = blk + 7 * i; qtDown = true; break; }
      if (qtDown) {
        qtX = ((p[0] & 0x3F) << 8) | p[1];
        qtY = ((p[2] & 0x3F) << 8) | p[3];
        qtLast = millis();
      }
    }
  } else if (qtDown && millis() - qtLast > 120) {
    qtDown = false;                       // no fresh report for a while: lifted
  }
  // The interrupt line, once it has shown it signals: down only while it is low or has
  // pulsed in the last 80 ms
  bool intLow = digitalRead(47) == LOW;
  if (qtDown && qtIntCount >= 3 && !intLow && millis() - qtIntAt > 80) qtDown = false;
  if (qtDown && !wasDown) { logPresses++; logLines = 0; }
  if (logPresses <= 3 && (qtDown || wasDown) && logLines < 30) {
    logLines++;
    Serial.printf("[tp] info %02x%s rpt %02x %02x %02x %02x %02x %02x %02x int %s (%lu edges, last %lu ms ago) -> %s\n",
                  info, okInfo ? "" : "(fail)", p[0], p[1], p[2], p[3], p[4], p[5], p[6], intLow ? "low" : "high",
                  (unsigned long)qtIntCount, (unsigned long)(millis() - qtIntAt), qtDown ? (fresh ? "down" : "down (held)") : "up");
  }
  if (!qtDown) return false;
  x = qtX; y = qtY;
  return true;
}
#endif   // HAL_KIND

// ----- canvas -> panel: push the bands that changed -----
static const int HAL_BAND = 8;
static uint32_t halHash[(HAL_LH + HAL_BAND - 1) / HAL_BAND];
static bool halHashValid = false;

void halFlush() {
  if (!halReady) return;
  const uint16_t* fb = (const uint16_t*)canvas.getBuffer();
  if (!fb) return;
  int runStart = -1;
  const int nb = (HAL_LH + HAL_BAND - 1) / HAL_BAND;
  for (int b = 0; b <= nb; b++) {
    bool dirty = false;
    if (b < nb) {
      int y0 = b * HAL_BAND, y1 = min(HAL_LH, y0 + HAL_BAND);
      const uint32_t* w = (const uint32_t*)(fb + y0 * HAL_LW);
      size_t n = (size_t)(y1 - y0) * HAL_LW / 2;
      uint32_t h = 2166136261u;
      for (size_t i = 0; i < n; i++) h = (h ^ w[i]) * 16777619u;
      if (!halHashValid || h != halHash[b]) { halHash[b] = h; dirty = true; }
    }
    if (dirty && runStart < 0) runStart = b;
    if (!dirty && runStart >= 0) {
      halPanelPush(fb, runStart * HAL_BAND, min(HAL_LH, b * HAL_BAND));
      runStart = -1;
    }
  }
  if (!halHashValid) Serial.println("[lcd] first full frame sent to the panel");
  halHashValid = true;
}

static void halFlushTask(void*) {
  for (;;) {
    halFlush();
    vTaskDelay(pdMS_TO_TICKS(25));
  }
}
#endif   // canvas boards

// ============================================================================
// Separate-bus XPT2046 (the original three boards)
// ============================================================================
#if defined(TOUCH_XPT_SEP)
#define XPT2046_IRQ  36
#define XPT2046_MOSI 32
#define XPT2046_MISO 39
#define XPT2046_CLK  25
#define XPT2046_CS   33
SPIClass touchSPI(VSPI);                 // the display is on HSPI
XPT2046_Touchscreen ts(XPT2046_CS, XPT2046_IRQ);
#endif

// ============================================================================
// Common entry points
// ============================================================================
bool halBegin() {
#if HAL_KIND == HAL_SPI
  lcd.init();
  lcd.setBrightness(255);
#else
  canvas.setColorDepth(16);
  #if HAL_KIND == HAL_RGB
  canvas.setPsram(false);               // keep CPU drawing off the bus the panel reads from
  #else
  canvas.setPsram(true);
  #endif
  if (!canvas.createSprite(HAL_LW, HAL_LH)) {
    canvas.setPsram(true);
    canvas.createSprite(HAL_LW, HAL_LH);
  }
  canvas.fillScreen(TFT_BLACK);
  bool panelOk = halPanelBegin();
  if (!panelOk) Serial.println("display: panel init failed; nothing will be shown (power-cycle the display)");
  halTouchPanelBegin();
  halReady = panelOk;                   // no flushing to a panel that didn't start
  xTaskCreatePinnedToCore(halFlushTask, "lcd", 4096, nullptr, 2, nullptr, 0);
#endif
#if defined(TOUCH_XPT_SEP)
  touchSPI.begin(XPT2046_CLK, XPT2046_MISO, XPT2046_MOSI, XPT2046_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);                    // raw coordinates; rotation is handled by the app
#endif
  return true;
}

// Sprites the interface draws into: internal RAM where it is plentiful enough, PSRAM on the
// CrowPanel and the 3.5" QSPI boards (internal RAM holds the canvas).
bool halSpritePsram() {
#if HAL_KIND == HAL_RGB || HAL_KIND == HAL_QSPI
  return true;
#else
  return false;
#endif
}

void halSetRotation(uint8_t r) {
#if HAL_KIND == HAL_SPI
  lcd.setRotation(halPanelRot(r));
#else
  // the canvas memory is always landscape; the interface's own rotation turns the drawing
  canvas.setRotation((r + 3) & 3);
#endif
}

// Backlight level, 0..255. The CrowPanel's backlight sits behind its STC8 helper and stays
// at full brightness.
void halSetBrightness(uint8_t v) {
#if HAL_KIND == HAL_SPI
  lcd.setBrightness(v);
#elif HAL_KIND == HAL_QSPI
  analogWrite(Q_BL, v);
#else
  (void)v;
#endif
}

void halSetPanelOpts(bool invert, bool swapRB) {
#if HAL_KIND == HAL_SPI
  auto c = lcd.panel.config();
  c.rgb_order = swapRB ? !LCD_RGB : LCD_RGB;
  lcd.panel.config(c);
  lcd.setRotation(lcd.getRotation());   // resends MADCTL with the new color order
  lcd.invertDisplay(invert);
#else
  (void)invert; (void)swapRB;
#endif
}

void halTouchRecover() {}

// Raw touch while pressed. Units: XPT2046 ADC counts, or the touch controller's pixels.
bool halTouchRaw(int& x, int& y) {
#if defined(TOUCH_XPT_SEP)
  if (!ts.touched()) return false;
  TS_Point p = ts.getPoint();
  if (p.z < TS_MIN_Z) return false;
  x = p.x; y = p.y;
  return true;
#elif HAL_KIND == HAL_SPI
  lgfx::touch_point_t tp;
  if (!lcd.getTouchRaw(&tp, 1)) return false;
  x = tp.x; y = tp.y;
  return true;
#else
  return halTouchPanelRaw(x, y);
#endif
}

// Best guess from raw touch units to landscape interface coordinates, used until the board
// has a saved calibration. The original three boards keep their tested defaults (config.h).
void halTouchGuess(int rx, int ry, int& lx, int& ly) {
#if defined(TOUCH_XPT_SEP)
  lx = map(rx, TS_MINX, TS_MAXX, 0, HAL_LW - 1);
  ly = map(ry, TS_MINY, TS_MAXY, 0, HAL_LH - 1);
  if (TOUCH_FLIP_X) lx = HAL_LW - 1 - lx;
  if (TOUCH_FLIP_Y) ly = HAL_LH - 1 - ly;
#elif defined(TOUCH_XPT_SHARED)
  lx = map(rx, 200, 3800, 0, HAL_LW - 1);
  ly = map(ry, 200, 3800, 0, HAL_LH - 1);
#elif HAL_KIND == HAL_SPI
  lx = ry * HAL_LW / LCD_H;               // controller reports the portrait panel's pixels
  ly = (LCD_W - 1 - rx) * HAL_LH / LCD_W;
#elif HAL_KIND == HAL_RGB
  lx = rx / 2;
  ly = ry / 2;
#else
  lx = ry;
  ly = 319 - rx;
#endif
}

void halLedBegin() {
#if defined(LED_RGB3)
  pinMode(LED_R, OUTPUT); pinMode(LED_G, OUTPUT); pinMode(LED_B, OUTPUT);
#endif
}

uint64_t halLedBlocked = 0;              // LED pins handed to the tuning knob

void halLed(bool r, bool g, bool b) {
#if defined(LED_RGB3)
  if (!((halLedBlocked >> LED_R) & 1)) digitalWrite(LED_R, r ? LOW : HIGH);   // common anode: LOW = on
  if (!((halLedBlocked >> LED_G) & 1)) digitalWrite(LED_G, g ? LOW : HIGH);
  if (!((halLedBlocked >> LED_B) & 1)) digitalWrite(LED_B, b ? LOW : HIGH);
#elif defined(LED_WS2812)
  static int last = -1;
  int v = (r ? 4 : 0) | (g ? 2 : 0) | (b ? 1 : 0);
  if (v == last) return;
  last = v;
  rgbLedWrite(LED_PIN, r ? 24 : 0, g ? 24 : 0, b ? 24 : 0);
#else
  (void)r; (void)g; (void)b;
#endif
}
