// M5Stack Tab5 screen, step 1: the full 1280x720 screen, touch, and the live radio state from
// the shared core. Implements core/ui_api.h. Later steps add the waterfall, the controls and
// the other screens. (part of the firmware build unit: included by main.cpp after the core)
#pragma once
#include "web_audio.h"                       // radio audio over jeSDR's web interface

namespace t5 {
const int W = HAL_LW, H = HAL_LH;            // 1280 x 720
const uint16_t BG = 0x0841, PANEL = 0x18E3, EDGE = 0x31A6, TEXT = 0xFFFF, DIM = 0x9CF3,
               ACCENT = 0x4D7F, GREEN = 0x2EA6, AMBER = 0xFD20, RED = 0xF8A2;
const int TOP_H = 120, STAT_H = 48, MTR_H = 70, BTN_H = 120;
const int BODY_Y = TOP_H + STAT_H + MTR_H, BODY_H = H - BODY_Y - BTN_H;

struct Btn { int x, y, w, h; const char* cap; };
Btn btnDn  = {16,          H - BTN_H + 12, 300, BTN_H - 24, "TUNE"};
Btn btnStp = {W / 2 - 150, H - BTN_H + 12, 300, BTN_H - 24, "STEP"};
Btn btnUp  = {W - 316,     H - BTN_H + 12, 300, BTN_H - 24, "TUNE"};

bool dirty = true;
uint32_t shownFreq = 0;
int shownDb = -999;
bool downNow = false;
int touches = 0;
uint32_t pressAt = 0, repeatAt = 0;
const Btn* pressed = nullptr;

bool inBtn(const Btn& b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }

void drawBtn(const Btn& b, const char* value, bool hot) {
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 14, hot ? ACCENT : PANEL);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 14, ACCENT);
  tft.setTextDatum(top_center);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextColor(hot ? BG : DIM);
  tft.drawString(b.cap, b.x + b.w / 2, b.y + 8);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextColor(hot ? BG : TEXT);
  tft.setTextDatum(middle_center);
  tft.drawString(value, b.x + b.w / 2, b.y + b.h / 2 + 12);
}

void drawFreq() {
  tft.fillRect(420, 0, W - 420, TOP_H, BG);
  char f[24];
  uint32_t hz = rig.freq;
  snprintf(f, sizeof f, "%lu.%03lu.%03lu", (unsigned long)(hz / 1000000), (unsigned long)(hz / 1000 % 1000), (unsigned long)(hz % 1000));
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextSize(2);
  tft.setTextColor(TEXT, BG);
  tft.setTextDatum(middle_right);
  tft.drawString(f, W - 24, TOP_H / 2 + 4);
  tft.setTextSize(1);
  shownFreq = hz;
}

void drawTop() {
  tft.fillRect(0, 0, 420, TOP_H, BG);
  int b = bandIndex(rig.freq);
  Btn band = {16, 16, 180, TOP_H - 32, "BAND"}, mode = {212, 16, 180, TOP_H - 32, "MODE"};
  drawBtn(band, b >= 0 ? BANDS[b].name : "--", false);
  drawBtn(mode, modeLabel(curMode()), false);
  drawFreq();
}

void drawStatus() {
  const int y = TOP_H;
  tft.fillRect(0, y, W, STAT_H, BG);
  tft.drawFastHLine(0, y + STAT_H - 1, W, EDGE);
  uint16_t dot;
  const char* lbl;
  if (DEMO_MODE) { dot = AMBER; lbl = "DEMO"; }
  else if (rig.online) { dot = GREEN; lbl = "LINKED TO jeSDR"; }
  else { dot = RED; lbl = WiFi.status() == WL_CONNECTED ? "NO RIG" : (wifiStuck ? "WI-FI STUCK: RESTART" : "NO WI-FI"); }
  tft.fillCircle(28, y + STAT_H / 2, 9, dot);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(middle_left);
  tft.setTextColor(DIM, BG);
  int x = 48 + tft.drawString(lbl, 48, y + STAT_H / 2) + 30;
  char b[48];
  snprintf(b, sizeof b, "STEP %s", stepShort(tuneStep).c_str());
  tft.setTextColor(ACCENT, BG);
  x += tft.drawString(b, x, y + STAT_H / 2) + 30;
  if (supplyOk) {
    snprintf(b, sizeof b, "%.1f V  %.1f A", (float)supplyV, (float)supplyA);
    tft.setTextColor(supplyV < 11.5f ? RED : (supplyV < 12.2f ? AMBER : DIM), BG);
    x += tft.drawString(b, x, y + STAT_H / 2) + 30;
  }
  int lvl = M5.Power.getBatteryLevel();
  if (lvl >= 0 && lvl <= 100) {
    bool chg = M5.Power.isCharging() == m5::Power_Class::is_charging;
    snprintf(b, sizeof b, chg ? "BAT %d%% CHG" : "BAT %d%%", lvl);
    tft.setTextColor(chg ? GREEN : (lvl < 15 ? RED : (lvl < 30 ? AMBER : DIM)), BG);
    x += tft.drawString(b, x, y + STAT_H / 2) + 30;
  }
  time_t now = time(nullptr);
  if (now > 1700000000) {
    struct tm lt, ut;
    localtime_r(&now, &lt);
    gmtime_r(&now, &ut);
    snprintf(b, sizeof b, "%02d:%02d   %02d:%02dz", lt.tm_hour, lt.tm_min, ut.tm_hour, ut.tm_min);
    tft.setTextDatum(middle_right);
    tft.setTextColor(TEXT, BG);
    tft.drawString(b, W - 24, y + STAT_H / 2);
  }
}

void drawMeter() {
  const int y = TOP_H + STAT_H, x0 = 24, bw = W - 300, bh = 26;
  tft.fillRect(0, y, W, MTR_H, BG);
  int db = rig.strengthOk ? rig.strength : DB_MIN;
  tft.drawRect(x0, y + 22, bw, bh, EDGE);
  int fill = dbToX(db, x0, bw) - x0;
  int s9 = dbToX(0, x0, bw) - x0;
  if (fill > 0) {
    tft.fillRect(x0 + 1, y + 23, min(fill, s9), bh - 2, GREEN);
    if (fill > s9) tft.fillRect(x0 + 1 + s9, y + 23, fill - s9, bh - 2, RED);
  }
  tft.setFont(&fonts::FreeSans9pt7b);
  tft.setTextDatum(bottom_center);
  tft.setTextColor(DIM, BG);
  const int marks[] = {-48, -36, -24, -12, 0, 20, 40};
  const char* labels[] = {"1", "3", "5", "7", "9", "+20", "+40"};
  for (int i = 0; i < 7; i++) tft.drawString(labels[i], dbToX(marks[i], x0, bw), y + 20);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextDatum(middle_left);
  tft.setTextColor(TEXT, BG);
  tft.drawString(rig.strengthOk ? sUnits(db).c_str() : "--", x0 + bw + 30, y + 35);
  shownDb = db;
}

void drawBody() {
  tft.fillRect(0, BODY_Y, W, BODY_H, BG);
  tft.drawRect(8, BODY_Y + 4, W - 16, BODY_H - 8, EDGE);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(top_left);
  tft.setTextColor(DIM, BG);
  tft.drawString("Tab5 full-resolution screen, step 1: the waterfall and the controls come next.", 28, BODY_Y + 20);
  tft.drawString("Touch test: draw here with a finger; the dots should sit right under it.", 28, BODY_Y + 50);
  char b[96];
  snprintf(b, sizeof b, "SETUP and the web page: http://%s/", WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString().c_str() : "(no Wi-Fi yet)");
  tft.drawString(b, 28, BODY_Y + 80);
}

void drawButtons() {
  tft.fillRect(0, H - BTN_H, W, BTN_H, BG);
  drawBtn(btnDn, "DOWN", pressed == &btnDn);
  drawBtn(btnStp, stepShort(tuneStep).c_str(), pressed == &btnStp);
  drawBtn(btnUp, "UP", pressed == &btnUp);
}

void drawAll() {
  tft.startWrite();
  tft.fillScreen(BG);
  drawTop(); drawStatus(); drawMeter(); drawBody(); drawButtons();
  tft.endWrite();
  dirty = false;
}

void tuneBy(int dir) {
  if (locked || !rig.freq) return;
  uint32_t f = rig.freq + (int32_t)dir * (int32_t)tuneStep;
  f = f / tuneStep * tuneStep;
  setFreq(f);
}

void onPress(int x, int y) {
  pressed = nullptr;
  if (inBtn(btnDn, x, y)) pressed = &btnDn;
  else if (inBtn(btnStp, x, y)) pressed = &btnStp;
  else if (inBtn(btnUp, x, y)) pressed = &btnUp;
  if (pressed == &btnDn) tuneBy(-1);
  else if (pressed == &btnUp) tuneBy(1);
  else if (pressed == &btnStp) {
    int i = 0;
    while (i < NSTEPS && STEPS[i] != tuneStep) i++;
    tuneStep = STEPS[(i + 1) % NSTEPS];
    dSub = true;
  }
  if (pressed) drawButtons();
}

void handleTouch() {
  T5Touch t = t5ReadTouch();
  uint32_t now = millis();
  if (t.down) {

    if (!downNow) {
      downNow = true;
      pressAt = repeatAt = now;
      if (touches < 12) { touches++; Serial.printf("[touch] press at %d,%d size %d\n", t.x, t.y, t.size); }
      onPress(t.x, t.y);
    } else if ((pressed == &btnDn || pressed == &btnUp) && now - pressAt > 450 && now - repeatAt > 90) {
      repeatAt = now;                         // hold to keep tuning
      tuneBy(pressed == &btnDn ? -1 : 1);
    }
    if (t.y > BODY_Y + 110 && t.y < BODY_Y + BODY_H - 10 && t.x > 12 && t.x < W - 12)
      tft.fillCircle(t.x, t.y, 6, GREEN);     // touch test
  } else if (downNow) {
    downNow = false;
    if (pressed) { pressed = nullptr; drawButtons(); }
  }
}
}  // namespace t5

// ---- core/ui_api.h ----
void splash(const char* line) {
  using namespace t5;
  tft.fillScreen(BG);
  tft.setTextDatum(middle_center);
  tft.setTextColor(ACCENT, BG);
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextSize(2);
  tft.drawString("jeSDR", W / 2, H / 2 - 90);
  tft.setTextSize(1);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextColor(DIM, BG);
  tft.drawString("companion display", W / 2, H / 2);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.drawString((String(BOARD_NAME) + "  v" + FW_VERSION).c_str(), W / 2, H / 2 + 50);
  tft.setTextColor(TEXT, BG);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.drawString(line, W / 2, H / 2 + 120);
}

bool uiRigPollAllowed() { return true; }
void showSetup() { t5::dirty = true; }        // SETUP is on the web page until the Tab5 has its own
void redrawCurrentScreen() { t5::dirty = true; }
void applyRotation() { t5::dirty = true; }    // the Tab5 stays in landscape
void startCalibration() {}                    // capacitive: nothing to calibrate
void uiWaterfallReset() {}
uint8_t brightLevel() { return (uint8_t)(BRIGHT_PCT[S.bright] * 255 / 100); }
void wakeScreen() { M5.Display.setBrightness(brightLevel()); }
void knobBegin() {}                           // no knob on the Tab5
void updateLed() { dSub = true; }             // the status dot stands in for an LED

void otaInstall() {
  // the full update screen comes with a later step; until then the web flasher updates the Tab5
  otaSetState(OTA_FAIL, "update the Tab5 from the web flasher for now");
}

void sendScreenSerial() {
  const int W = t5::W, H = t5::H;
  Serial.write((const uint8_t*)"JSCR", 4);
  uint8_t hdr[5] = {(uint8_t)(W & 255), (uint8_t)(W >> 8), (uint8_t)(H & 255), (uint8_t)(H >> 8), 1};
  Serial.write(hdr, 5);
  for (int y = 0; y < H; y++) {
    tft.readRectRGB(0, y, W, 1, shotRgb);
    int o = 2, x = 0;
    while (x < W) {
      const uint8_t* p = shotRgb + x * 3;
      uint16_t c = ((p[0] & 0xF8) << 8) | ((p[1] & 0xFC) << 3) | (p[2] >> 3);
      int run = 1;
      while (x + run < W && run < 255) {
        const uint8_t* q = shotRgb + (x + run) * 3;
        if ((((q[0] & 0xF8) << 8) | ((q[1] & 0xFC) << 3) | (q[2] >> 3)) != c) break;
        run++;
      }
      shotOut[o++] = (uint8_t)run;
      shotOut[o++] = c & 255;
      shotOut[o++] = c >> 8;
      x += run;
    }
    shotOut[0] = (o - 2) & 255;
    shotOut[1] = (o - 2) >> 8;
    Serial.write(shotOut, o);
  }
  Serial.write((const uint8_t*)"DONE", 4);
}

void handleShotBmp() {
  if (!webAuth()) return;
  const int W = t5::W, H = t5::H;
  const uint32_t rowBytes = W * 3;
  const uint32_t size = 54 + rowBytes * H;
  uint8_t h[54] = {0};
  h[0] = 'B'; h[1] = 'M';
  memcpy(h + 2, &size, 4);
  h[10] = 54; h[14] = 40;
  int32_t w32 = W, h32 = H;
  memcpy(h + 18, &w32, 4);
  memcpy(h + 22, &h32, 4);
  h[26] = 1; h[28] = 24;
  uint32_t img = rowBytes * H;
  memcpy(h + 34, &img, 4);
  web.sendHeader("Cache-Control", "no-store");
  web.setContentLength(size);
  web.send(200, "image/bmp", "");
  web.sendContent((const char*)h, 54);
  for (int y = H - 1; y >= 0; y--) {
    tft.readRectRGB(0, y, W, 1, shotRgb);
    for (int x = 0; x < W; x++) { uint8_t t = shotRgb[x * 3]; shotRgb[x * 3] = shotRgb[x * 3 + 2]; shotRgb[x * 3 + 2] = t; }
    web.sendContent((const char*)shotRgb, rowBytes);
  }
}

// The Tab5's Wi-Fi is an ESP32-C6 running Espressif's ESP-Hosted firmware. If it is older
// than what this build expects, fetch the matching radio firmware and restart once.
void checkRadioUpdate() {
  static bool done = false;
  if (done || WiFi.status() != WL_CONNECTED) return;
  done = true;
  if (!hostedHasUpdate()) return;
  splash("Updating the Wi-Fi radio, please wait");
  Serial.printf("ESP-Hosted radio update from %s\n", hostedGetUpdateURL());
  if (updateEspHostedSlave()) {
    splash("Radio updated, restarting");
    delay(1500);
    ESP.restart();
  }
  t5::dirty = true;
}

void uiSetup(uint32_t maint) {
  (void)maint;                                 // the update maintenance mode is for boards without PSRAM
  auto cfg = M5.config();
  cfg.serial_baudrate = 0;                     // the core started the serial port
  cfg.internal_spk = false;                    // web_audio.h drives the codec itself
  cfg.internal_mic = false;
  M5.begin(cfg);
  M5.Display.setRotation(1);
  M5.Display.setBrightness(brightLevel());
  Serial.printf("[boot] Tab5 screen %dx%d (M5Unified, board %d)\n", M5.Display.width(), M5.Display.height(), (int)M5.getBoard());
  if (!DEMO_MODE && S.audio) webAudioBegin();
  if (!DEMO_MODE) {
    splash(wifiConfigured() ? ("Connecting to " + S.ssid).c_str() : "Wi-Fi not set up: use the web page");
    coreStartNetwork();
  }
  screen = SCR_MAIN;
  t5::drawAll();
}

void uiLoop() {
  M5.update();
  checkRadioUpdate();
  t5::handleTouch();
  if (webAudioPoll()) dSub = true;
  if (themeDirty) { themeDirty = false; M5.Display.setBrightness(brightLevel()); }
  if (supplyDirty) { supplyDirty = false; dSub = true; }
  if (t5::dirty) { t5::drawAll(); dHeader = dSub = dMeter = false; return; }
  tft.startWrite();
  if (dHeader || rig.freq != t5::shownFreq) { dHeader = false; t5::drawTop(); }
  if (dMeter || (rig.strengthOk ? rig.strength : DB_MIN) != t5::shownDb) { dMeter = false; t5::drawMeter(); }
  static uint32_t lastSec = 0;
  if (millis() - lastSec > 1000) { lastSec = millis(); dSub = true; }
  if (dSub) { dSub = false; t5::drawStatus(); }
  tft.endWrite();
  static uint32_t logAt = 0;
  if (millis() - logAt > 10000) {
    logAt = millis();
    if (t5Dropped) { Serial.printf("[touch] last 10 s: %lu edge or palm contacts ignored\n", (unsigned long)t5Dropped); t5Dropped = 0; }
  }
  delay(2);
}
