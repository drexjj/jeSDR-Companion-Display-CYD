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
#if HAL_KIND == HAL_TAB5
  #include "tab5_lgfx.h"                 // LovyanGFX's Tab5 driver + the ST7121 panel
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

#if HAL_KIND == HAL_TAB5
// ----- M5Stack Tab5: LovyanGFX's own Tab5 driver (both panel versions), used in landscape -----
JeTab5 lcd;
static uint16_t* halLine = nullptr;      // two doubled rows

bool halPanelBegin() {
  // The panel sometimes doesn't answer the first time, e.g. straight after a USB flash
  // reset, before its power has settled: try a few times.
  bool ok = false;
  for (int i = 0; i < 3 && !ok; i++) {
    ok = lcd.init();
    if (!ok) { Serial.printf("display: panel init attempt %d failed\n", i + 1); delay(250); }
  }
  if (!ok) return false;
  lcd.setRotation(1);
  lcd.setBrightness(200);
  Serial.printf("[lcd] Tab5 panel %s (touch firmware %d), %dx%d\n", lcd.panelName, lcd.touchFw,
                (int)lcd.width(), (int)lcd.height());
  lcd.fillScreen(TFT_BLACK);
  halLine = (uint16_t*)heap_caps_malloc(HAL_LW * 2 * 2 * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  return halLine != nullptr;
}

void halPanelPush(const uint16_t* fb, int y0, int y1) {
  if (!halLine) return;
  const int W2 = HAL_LW * 2;
  lcd.startWrite();
  for (int y = y0; y < y1; y++) {
    const uint16_t* s = fb + y * HAL_LW;
    for (int x = 0; x < HAL_LW; x++) { uint16_t c = s[x]; halLine[2 * x] = c; halLine[2 * x + 1] = c; }
    memcpy(halLine + W2, halLine, W2 * sizeof(uint16_t));
    lcd.pushImage(0, 2 * y, W2, 2, (const lgfx::swap565_t*)halLine);
  }
  lcd.endWrite();
}

// Tab5 touch, for the ST7121/ST7123 controller (I2C 0x55). Two fixes from SteffenLav's
// qmx-panadapter, which runs on the same hardware:
//  - the bus runs at 100 kHz: the ST7121's touch chip does not answer reliably at 400 kHz;
//  - the panel reports phantom presses on its last column (panel x 719, the long edge of the
//    landscape screen) with a contact area of 1; real touches there have area 2 or more.
//    Those reports are dropped.
// Also: a failed read keeps the last state, a lift counts only after three empty reads in a
// row, and a new touch only after two reads that agree. GT911 units (ILI9881C panel) use the
// library read.
static uint32_t tpErr = 0, tpReads = 0, tpEdge = 0;   // for the serial log
static int tpArea = 0;                                  // contact area of the last point

// -1 = I2C failure, 0 = no finger, 1 = finger at x,y (ST7121/ST7123 register map).
// As ESPHome's st7123 driver: the reporting table is read in ONE transaction, from the
// advanced-info register (0x0010) through the last touch point. That read is what clears INT
// and lets the controller report the next frame; reading the parts separately (as LovyanGFX
// does) leaves the controller holding a stale frame, then stalling.
static uint8_t tpMaxT = 0;
static uint32_t tpReadAt = 0;
static bool stRd(uint16_t reg, uint8_t* d, size_t n) {
  uint8_t w[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
  return lgfx::i2c::transactionWriteRead(1, 0x55, w, 2, d, n, 100000).has_value();
}
static int stTouchRead(int& x, int& y) {
  if (!tpMaxT) {
    uint8_t m = 0;
    if (!stRd(0x0009, &m, 1)) return -1;
    tpMaxT = (m >= 1 && m <= 10) ? m : 10;
  }
  uint8_t d[4 + 10 * 7];
  tpReadAt = millis();
  if (!stRd(0x0010, d, 4 + tpMaxT * 7)) return -1;
  if (!(d[0] & 0x08)) return 0;              // no coordinates in this frame
  for (int i = 0; i < tpMaxT; i++) {
    const uint8_t* r = d + 4 + i * 7;
    if (!(r[0] & 0x80)) continue;            // slot not valid
    int tx = ((r[0] & 0x3F) << 8) | r[1], ty = ((r[2] & 0x3F) << 8) | r[3], area = r[4];
    if (tx > 719 || ty > 1279) return -1;
    // Phantoms on the long edges: qmx-panadapter saw x 719 with area 1; this unit reports a
    // large blob (area 17..32) in the middle of either long edge (x 0 or 719, y ~630) that
    // can sit there for minutes. Real fingertips read area 2..16. So: nothing on the two
    // outermost columns, and nothing palm-sized, counts.
    if (tx <= 2 || tx >= 717 || area >= 24) { tpEdge++; continue; }
    x = tx; y = ty; tpArea = area;
    return 1;
  }
  return 0;
}

// INT (GPIO 23) is held high when idle and pulses low when a frame is ready (ESPHome, M5Stack's
// BSP). A frame is read on that pulse; while a finger is down and INT goes quiet for 200 ms,
// one read confirms it. Units whose INT never pulses fall back to polling.
static volatile uint32_t tpIntN = 0, tpIntAt = 0;
static volatile bool tpIntFlag = false;
static void IRAM_ATTR tpIsr() { tpIntN++; tpIntAt = millis(); tpIntFlag = true; }
static bool tpIntMode = false;

static volatile bool tpForget = false;         // set by halTouchRecover(): drop the held state

bool halTouchPanelRaw(int& x, int& y) {
  static int px = -1, py = -1, hx = 0, hy = 0, empties = 0;
  static bool held = false;
  if (tpForget) { tpForget = false; held = false; px = py = -1; empties = 0; tpIntFlag = false; }
  {                                        // TEMP diagnostic: where a held touch sits
    static uint32_t lastHeldLog = 0;
    if (held && millis() - lastHeldLog > 2000) {
      lastHeldLog = millis();
      Serial.printf("[tp] held at x %d y %d area %d\n", hx, hy, tpArea);
    }
  }
  int rx = 0, ry = 0, r;
  bool st = strcmp(lcd.panelName, "ILI9881C") != 0;
  if (st && tpIntMode && !tpIntFlag && digitalRead(23) == LOW && millis() - tpReadAt > 30)
    tpIntFlag = true;                            // INT held low: a frame is waiting, read it
  if (st && tpIntMode && tpIntN > 0) {             // interrupt-driven
    if (!tpIntFlag) {
      if (!held) return false;                     // nothing new, no finger
      if (millis() - tpIntAt < 200) { x = hx; y = hy; return true; }
    }
    tpIntFlag = false;
  }
  if (!st) {
    lgfx::touch_point_t tp;
    r = lcd.getTouchRaw(&tp, 1) ? 1 : 0;
    rx = tp.x; ry = tp.y; tpArea = tp.size;
    if (r && (rx < 0 || rx > 719 || ry < 0 || ry > 1279)) r = -1;
  } else {
    r = stTouchRead(rx, ry);
  }
  tpReads++;
  if (r < 0) tpErr++;
  {                                        // TEMP diagnostic: state changes and error counts
    static int lastR = -2, logs = 0;
    static uint32_t lastSum = 0;
    if (logs < 80 && r != lastR && r >= 0) {
      logs++;
      if (r) Serial.printf("[tp] %lu ms: down x %d y %d area %d\n", (unsigned long)millis(), rx, ry, tpArea);
      else   Serial.printf("[tp] %lu ms: up\n", (unsigned long)millis());
    }
    if (r >= 0) lastR = r;
    if (millis() - lastSum > 10000) {
      lastSum = millis();
      static uint32_t lastInt = 0;
      Serial.printf("[tp] last 10 s: %lu reads, %lu failed, %lu edge phantoms dropped, %lu INT pulses\n",
                    (unsigned long)tpReads, (unsigned long)tpErr, (unsigned long)tpEdge,
                    (unsigned long)(tpIntN - lastInt));
      lastInt = tpIntN;
      tpErr = tpReads = tpEdge = 0;
    }
  }
  if (r < 0) {                             // failed read: keep what we had
    if (held) { x = hx; y = hy; }
    return held;
  }
  if (r == 0) {
    px = py = -1;
    if (held && ++empties < 3) { x = hx; y = hy; return true; }
    held = false; empties = 0;
    return false;
  }
  empties = 0;
  bool agree = px >= 0 && abs(rx - px) < 60 && abs(ry - py) < 60;
  px = rx; py = ry;
  if (!held && !agree) return false;       // first read of a new touch: wait for a second
  held = true;
  x = hx = rx; y = hy = ry;
  return true;
}

void halTouchPanelBegin() {
  if (strcmp(lcd.panelName, "ILI9881C") == 0) return;   // GT911 units: as the library sets it
  // reset the controller (IO expander 0x43, bit 5, active low) and wait until it has started
  lgfx::i2c::bitOff(1, 0x43, 0x05, 0x20, 100000); delay(5);
  lgfx::i2c::bitOn(1, 0x43, 0x05, 0x20, 100000);  delay(30);
  for (int i = 0; i < 20; i++) {
    uint8_t st = 0;
    if (stRd(0x0001, &st, 1) && (st & 0x0F) != 0x1) {
      Serial.printf("[tp] touch controller ready (status %02X)\n", st);
      break;
    }
    delay(10);
  }
  tpMaxT = 0;
  pinMode(23, INPUT_PULLUP);
  attachInterrupt(23, tpIsr, FALLING);
  { int x, y; stTouchRead(x, y); }               // clear anything pending
  tpIntMode = true;
  Serial.println("[tp] touch read on INT (GPIO 23)");
}

// A touch the chip keeps reporting long after any finger has gone: its no-touch reference
// has drifted. Restarting the controller makes it measure a fresh one.
void halTouchRecover() {
  if (strcmp(lcd.panelName, "ILI9881C") == 0) return;
  Serial.println("[tp] touch stuck down: restarting the touch controller");
  detachInterrupt(23);
  lgfx::i2c::bitOff(1, 0x43, 0x05, 0x20, 100000); delay(5);
  lgfx::i2c::bitOn(1, 0x43, 0x05, 0x20, 100000);  delay(30);
  for (int i = 0; i < 20; i++) {
    uint8_t st = 0;
    if (stRd(0x0001, &st, 1) && (st & 0x0F) != 0x1) break;
    delay(10);
  }
  tpMaxT = 0;
  { int x, y; stTouchRead(x, y); }
  tpForget = true;
  attachInterrupt(23, tpIsr, FALLING);
}

#elif HAL_KIND == HAL_RGB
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

// touch is part of the ST77922: I2C 38/39 at 0x55, reset 48
static bool qtDown = false;
static int qtX = 0, qtY = 0;
static uint32_t qtLast = 0;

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
}

bool halTouchPanelRaw(int& x, int& y) {
  uint8_t info = 0;
  if (qtRead(0x0010, &info, 1) && (info & 0x08)) {
    uint8_t p[7] = {0};
    if (qtRead(0x0014, p, 7)) {
      qtDown = (p[0] & 0x80) != 0;
      if (qtDown) {
        qtX = ((p[0] & 0x3F) << 8) | p[1];
        qtY = ((p[2] & 0x3F) << 8) | p[3];
        qtLast = millis();
      }
    }
  } else if (qtDown && millis() - qtLast > 120) {
    qtDown = false;                       // no fresh report for a while: lifted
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
// Tab5 (large sprites) and the CrowPanel (internal RAM holds the canvas).
bool halSpritePsram() {
#if HAL_KIND == HAL_TAB5 || HAL_KIND == HAL_RGB || HAL_KIND == HAL_QSPI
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
#if HAL_KIND == HAL_SPI || HAL_KIND == HAL_TAB5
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

#if HAL_KIND != HAL_TAB5
void halTouchRecover() {}
#endif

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
#elif HAL_KIND == HAL_TAB5
  lx = ry / 2;
  ly = (719 - rx) / 2;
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
