// M5Stack Tab5 screen: the full 1280x720 screen, touch, the live radio state from the shared
// core, and the spectrum and waterfall (ui_tab5/scope.h). Implements core/ui_api.h. Later steps
// add the control tiles and the other screens. (part of the firmware build unit: included by main.cpp after the core)
#pragma once
#include "web_audio.h"                       // radio audio over jeSDR's web interface

namespace t5 {
const int W = HAL_LW, H = HAL_LH;            // 1280 x 720
// colors: the day set, or SETUP > Night theme's red set that keeps night vision
uint16_t BG, PANEL, EDGE, TEXT, DIM, ACCENT, GREEN, AMBER, RED;
bool nightT5 = false;
void applyNightT5(bool night) {
  nightT5 = night;
  if (!night) { BG = 0x0841; PANEL = 0x18E3; EDGE = 0x31A6; TEXT = 0xFFFF; DIM = 0x9CF3; ACCENT = 0x4D7F; GREEN = 0x2EA6; AMBER = 0xFD20; RED = 0xF8A2; }
  else        { BG = 0x0000; PANEL = 0x1800; EDGE = 0x3800; TEXT = 0xF9A0; DIM = 0x9000; ACCENT = 0xD8A0; GREEN = 0xFB20; AMBER = 0xFC60; RED = 0xF800; }
}
const int TOP_H = 100, STAT_H = 44, MTR_H = 56, BTN_H = 104, TILE_H = 100;
const int BODY_Y = TOP_H + STAT_H + MTR_H, BODY_H = H - BODY_Y - BTN_H - TILE_H;   // the scope
uint32_t lastTouchAt = 0;                       // for dimming (ui_tab5/extras.h)
uint32_t heardDrawnAt = 0;                      // the who-heard-me page (ui_tab5/maps.h)
bool dimmedNow = false;
enum UiPage { PG_MAIN, PG_SETUP, PG_WIFI, PG_KEYS, PG_BAND, PG_MODE, PG_DEC, PG_SPOTS, PG_MACROS, PG_MEM, PG_COND, PG_POWER, PG_HEARD, PG_FREQ, PG_LOG, PG_LOGF, PG_KNOB, PG_REC };
UiPage page = PG_MAIN;

struct Btn { int x, y, w, h; const char* cap; };
const int BW = (W - 7 * 16) / 6;
Btn btnDn  = {16,                H - BTN_H + 12, BW, BTN_H - 24, "TUNE"};
Btn btnFrq = {16 + (BW + 16),     H - BTN_H + 12, BW, BTN_H - 24, "FREQ"};
Btn btnUp  = {16 + 2 * (BW + 16), H - BTN_H + 12, BW, BTN_H - 24, "TUNE"};
Btn btnLog = {16 + 3 * (BW + 16), H - BTN_H + 12, BW, BTN_H - 24, "LOG"};   // jeSDR's logbook
int shownSfi = -2;                        // what the CONDITIONS tile shows
Btn btnSpn = {16 + 4 * (BW + 16), H - BTN_H + 12, BW, BTN_H - 24, "SPAN"};
Btn btnLck = {16 + 5 * (BW + 16), H - BTN_H + 12, BW, BTN_H - 24, "VFO"};

bool dirty = true;
uint32_t shownFreq = 0;
int shownDb = -999;
bool downNow = false;
int touches = 0;
uint32_t pressAt = 0, repeatAt = 0;
int lastX = 0;
const Btn* pressed = nullptr;

bool inBtn(const Btn& b, int x, int y) { return x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h; }
void drawAll();
void drawDecodesT5(); void drawSpotsT5(); void drawMacrosT5(); void drawMemT5(); void drawCondT5(); void drawRecT5();
bool screensPress(int x, int y);
void onPowerPress(int x, int y); void drawPowerT5();
void drawHeardT5(); void onHeardPress(int x, int y); void showFreqPad(); struct R; void drawWorldMapT5(const R& m);
void drawLogFormT5(); void drawLogListT5(); void showLogForm(const char* call); void logPoll();     // ui_tab5/logbook.h
void onLogFormPress(int x, int y); void onLogListPress(int x, int y);
void showLogFromDecode(const Ft8Decode& d); void showLogFromSpot(const Spot& s); int drawWorkedMark(const char* call, int x, int y, uint16_t bg, lgfx::LovyanGFX* g = nullptr);
}  // namespace t5
namespace uk { void setPower(bool on); }      // (ui_tab5/usb_knob.h: the USB-A port's 5 V)
#if HPSDR_OK
namespace ue { bool present(); bool linkUp(); const char* infoText(); }   // (ui_tab5/usb_eth.h)
#endif
#include "scope.h"
#include "controls.h"
#include "setup.h"
#include "screens.h"
#include "logbook.h"
#include "digi.h"
#include "extras.h"
#include "maps.h"
#ifdef ESP_PLATFORM
#include "usb_knob.h"                         // a USB volume knob on the USB-A port
#endif

namespace t5 {
void drawFreq();
void drawButtons();
// The USB knob, like the CYD's tuning knob. Turn: on the main screen, the control whose panel is
// open (tap SPKR for the speaker), otherwise tune by the tuning step, faster spins taking bigger
// strides; on the FT8 decodes and macros pages, the speaker. Press: the next tuning step. Hold
// (a knob that reports how long it is held): VFO LOCK.
// turning the knob or the mouse wheel by st clicks
void knobTurn(int st) {
  if (!st) return;
  if (page == PG_DEC || page == PG_MACROS) {      // the speaker, shown in the title bar
    for (int i = 0; i < abs(st) && i < 20; i++) ctlStep(C_VOL, st > 0 ? 1 : -1);
    drawSpkTitle();
    return;
  }
  if (page != PG_MAIN) return;
  static uint32_t lastAt = 0;
  if (millis() - lastAt < 60 && abs(st) >= 2) st *= 4;   // a fast spin covers more ground
  lastAt = millis();
  if (panelCtl >= 0) {
    for (int i = 0; i < abs(st) && i < 20; i++) ctlStep(panelCtl, st > 0 ? 1 : -1);
    panelTouched = millis();
    dPanel = true;
  } else if (!locked && rig.freq) {               // tune, snapping to the step first (like TUNE)
    int64_t f = rig.freq, s = tuneStep, n = st;
    int64_t base = (f / s) * s;
    if (f != base) { f = n > 0 ? base + s : base; n += n > 0 ? -1 : 1; }
    f += n * s;
    setFreq((uint32_t)constrain(f, (int64_t)100000, (int64_t)60000000));
  }
}
void knobNextStep() {                             // the knob's press, the mouse's right button
  if (page != PG_MAIN) return;
  int i = 0;
  while (i < NSTEPS && STEPS[i] != tuneStep) i++;
  tuneStep = STEPS[(i + 1) % NSTEPS];
  dSub = true;
  drawFreq();
}
void knobLock() {                                 // the knob's hold, the mouse's middle button
  if (page != PG_MAIN) return;
  locked = !locked;
  dSub = true;
  drawButtons();
  drawFreq();
}

void usbKnobPoll() {
#ifdef ESP_PLATFORM
  int st = uk::steps, pr = uk::presses;
  bool hold = false;
  static bool holdDone = false;
  if (uk::btnDown && !holdDone && millis() - uk::btnDownAt > 700) { holdDone = true; hold = true; uk::btnDown = false; }
  if (!uk::btnDown && !hold) holdDone = false;
  if (!st && !pr && !hold) return;
  uk::steps -= st;
  uk::presses -= pr;
  // many knobs send two key reports for each click: S.usbDiv reports make one step
  static int acc = 0;
  static uint32_t accAt = 0;
  if (st) {
    if (millis() - accAt > 400) acc = 0;          // a half click left over long ago
    accAt = millis();
    acc += st;
    st = acc / (int)S.usbDiv;
    acc -= st * (int)S.usbDiv;
  }
  if (dimmedNow) { wakeScreen(); return; }       // the first touch of the knob only wakes the screen
  wakeScreen();
  knobTurn(st);
  if (pr) knobNextStep();
  if (hold) knobLock();
#endif
}

// ---- a USB mouse: a pointer; the left button is a finger on the screen (tap, drag), the wheel
// turns like the knob, the right button steps the tuning step, the middle one locks the VFO ----
// The pointer: a 12 x 17 arrow drawn three times the size (36 x 51). B outline, W fill.
const char* const CUR_ART[] = {
  "B...........", "BB..........", "BWB.........", "BWWB........", "BWWWB.......", "BWWWWB......",
  "BWWWWWB.....", "BWWWWWWB....", "BWWWWWWWB...", "BWWWWWWWWB..", "BWWWWWBBBBB.", "BWWBWWB.....",
  "BWB.BWWB....", "BB..BWWB....", "B....BWWB...", ".....BWWB...", "......BB...."};
const int CUR_S = 3, CUR_W = 12 * CUR_S, CUR_H = 17 * CUR_S;
int curX = W / 2, curY = H / 2;
bool curShown = false;
int curBx = 0, curBy = 0, curBw = 0, curBh = 0;
lgfx::swap565_t curBg[CUR_W * CUR_H];             // the screen under the pointer
lgfx::swap565_t curImg[CUR_W * CUR_H];            // what the pointer's square looks like on screen
lgfx::swap565_t curNow[CUR_W * CUR_H];

bool mouseActive() {
#ifdef ESP_PLATFORM
  return uk::mousePresent && millis() - uk::mouseAt < 20000;   // the pointer hides after 20 s
#else
  return false;
#endif
}
void curCompose() {                               // the background with the arrow on it
  for (int y = 0; y < curBh; y++)
    for (int x = 0; x < curBw; x++) {
      char c = CUR_ART[y / CUR_S][x / CUR_S];
      lgfx::swap565_t& o = curImg[y * curBw + x];
      if (c == 'B') o.raw = 0x0000;
      else if (c == 'W') o.raw = 0xFFFF;
      else o = curBg[y * curBw + x];
    }
}
// Something drew under the pointer: take the new pixels into the background. A pixel that
// differs from what the pointer's square looked like was drawn over since.
bool curReconcile() {
  tft.readRect(curBx, curBy, curBw, curBh, curNow);
  bool changed = false;
  for (int i = 0; i < curBw * curBh; i++)
    if (curNow[i].raw != curImg[i].raw) { curBg[i] = curNow[i]; changed = true; }
  return changed;
}
// After each pass of the loop: the pointer is drawn only when it moved, appeared, or the screen
// under it changed, so it doesn't flicker.
// A screenshot: take the pointer off the screen first (the next loop puts it back)
void cursorOffForShot() {
  if (!curShown) return;
  curReconcile();
  tft.pushImage(curBx, curBy, curBw, curBh, curBg);
  curShown = false;
}
void cursorUpdate() {
  bool want = mouseActive();
  if (curShown) {
    bool changed = curReconcile();
    bool moved = curX != curBx || curY != curBy;
    if (!want || moved) {                         // take it away: the background back
      tft.pushImage(curBx, curBy, curBw, curBh, curBg);
      curShown = false;
    } else {
      if (changed) { curCompose(); tft.pushImage(curBx, curBy, curBw, curBh, curImg); }
      return;
    }
  }
  if (!want) return;
  curBx = curX; curBy = curY;
  curBw = min(CUR_W, W - curX); curBh = min(CUR_H, H - curY);
  if (curBw <= 0 || curBh <= 0) return;
  tft.readRect(curBx, curBy, curBw, curBh, curBg);
  curCompose();
  tft.pushImage(curBx, curBy, curBw, curBh, curImg);
  curShown = true;
}
bool mouseLeftDown() {
#ifdef ESP_PLATFORM
  return mouseActive() && (uk::mouseBtn & 1);
#else
  return false;
#endif
}
void mousePoll() {
#ifdef ESP_PLATFORM
  if (!uk::mousePresent) return;
  int dx = uk::mouseDx, dy = uk::mouseDy, wh = uk::mouseWheel;
  uk::mouseDx -= dx; uk::mouseDy -= dy; uk::mouseWheel -= wh;
  if (dx || dy) {
    float m = sqrtf((float)(dx * dx + dy * dy));
    float g = 1.0f + min(m / 6.0f, 3.0f);         // faster moves go further
    curX = constrain(curX + (int)lroundf(dx * g), 0, W - 1);
    curY = constrain(curY + (int)lroundf(dy * g), 0, H - 1);
    if (dimmedNow) wakeScreen();
    lastTouchAt = millis();
  }
  if (wh) { if (dimmedNow) wakeScreen(); else { lastTouchAt = millis(); knobTurn(wh); } }
  static uint8_t was = 0;
  uint8_t b = uk::mouseBtn;
  if ((b & 2) && !(was & 2)) knobNextStep();      // right
  if ((b & 4) && !(was & 4)) knobLock();          // middle
  was = b;
#endif
}
void onPress(int x, int y);                       // below: a tap anywhere
// ---- a USB keyboard ----
// In a text box: types, Backspace deletes, Enter is OK, Esc goes back; Tab moves on to the next
// box of the log form. On the frequency keypad: digits and '.', Enter (kHz from 100 up, else MHz),
// or K / M. On the main screen: Left / Right tune (or adjust the open control), Up / Down change
// the tuning step, Page Up / Page Down change band, a digit starts a frequency, and letters open
// pages: B band, M mode, L log, S spots, D FT8 decodes, C conditions, H who heard me, F frequency,
// K VFO lock, Tab the next control page. Esc goes back everywhere.
enum : uint16_t { KY_ENTER = 0x28, KY_ESC = 0x29, KY_BKSP = 0x2A, KY_TAB = 0x2B, KY_DEL = 0x4C, KY_RIGHT = 0x4F,
                  KY_LEFT = 0x50, KY_DOWN = 0x51, KY_UP = 0x52, KY_PGUP = 0x4B, KY_PGDN = 0x4E, KY_KPENTER = 0x58 };

// the character a key types (0 none), US layout
char keyChar(uint16_t k, bool shift) {
  if (k >= 0x04 && k <= 0x1D) return (char)((shift ? 'A' : 'a') + k - 0x04);
  if (k >= 0x1E && k <= 0x27) { static const char N[] = "1234567890", S[] = "!@#$%^&*()"; return (shift ? S : N)[k - 0x1E]; }
  if (k >= 0x59 && k <= 0x62) return "1234567890"[k - 0x59];          // keypad
  switch (k) {
    case 0x2C: return ' ';
    case 0x2D: return shift ? '_' : '-';   case 0x2E: return shift ? '+' : '=';
    case 0x2F: return shift ? '{' : '[';   case 0x30: return shift ? '}' : ']';
    case 0x31: return shift ? '|' : '\\';  case 0x33: return shift ? ':' : ';';
    case 0x34: return shift ? '"' : '\'';  case 0x35: return shift ? '~' : '`';
    case 0x36: return shift ? '<' : ',';   case 0x37: return shift ? '>' : '.';
    case 0x38: return shift ? '?' : '/';
    case 0x54: return '/'; case 0x55: return '*'; case 0x56: return '-'; case 0x57: return '+'; case 0x63: return '.';
  }
  return 0;
}

void keyBack() { if (page != PG_MAIN) onPress(20, TITLE_H / 2); else { closePanel(); drawAll(); } }   // the Back button

void freqPadKey(uint16_t k, char ch) {
  if (k == KY_ENTER || k == KY_KPENTER || ch == 'k' || ch == 'K' || ch == 'm' || ch == 'M') {
    if (!feT5.length()) return;
    double v = atof(feT5.c_str());
    bool mhz = ch == 'm' || ch == 'M' || ((ch != 'k' && ch != 'K') && (feT5.indexOf('.') >= 0 || v < 100));
    double hz = v * (mhz ? 1e6 : 1e3);
    if (hz >= 100000 && hz <= 60000000) { if (!locked) setFreq((uint32_t)(hz + 0.5)); drawAll(); return; }
    feT5 = "";
  } else if (k == KY_BKSP) { if (feT5.length()) feT5.remove(feT5.length() - 1); }
  else if (k == KY_DEL) feT5 = "";
  else if (ch == ',') ch = '.';
  if ((isdigit((unsigned char)ch) || ch == '.') && feT5.length() < 10 && !(ch == '.' && feT5.indexOf('.') >= 0)) feT5 += ch;
  tft.startWrite(); drawFreqText(); tft.endWrite();
}

void keyPress(uint16_t key, bool repeat) {
  uint16_t k = key & 0xFF;
  bool shift = key & 0x100, ctrl = key & 0x200;    // usb_knob.h: KM_SHIFT, KM_CTRL
  char ch = ctrl ? 0 : keyChar(k, shift);
  if (k == KY_ESC && !repeat) { keyBack(); return; }
  switch (page) {
    case PG_KEYS:                                   // a text box
      if (k == KY_ENTER || k == KY_KPENTER) { if (!repeat) kbDone(); }
      else if (k == KY_TAB && kbFor == KB_LOGF && !repeat) {   // the next box of the log form
        int next = (lfField + (shift ? 7 : 1)) % 8;
        kbDone();
        if (page == PG_LOGF) { lfField = next; showKeys(KB_LOGF, lfFields[next].label, lfFields[next].text); kbFresh = true; }
      } else if (k == KY_BKSP) { kbFresh = false; if (kbText.length()) kbText.remove(kbText.length() - 1); tft.startWrite(); drawKbText(); tft.endWrite(); }
      else if (ch && kbText.length() < 64) {
        if (kbFresh) kbText = "";                 // a box moved to with Tab: typing replaces what's there
        kbFresh = false;
        kbText += ch;
        tft.startWrite(); drawKbText(); tft.endWrite();
      }
      return;
    case PG_FREQ: freqPadKey(k, ch); return;
    case PG_LOGF:                                   // typing goes into a box; Enter logs (or saves)
      if (repeat) return;
      if (k == KY_ENTER || k == KY_KPENTER) { onPress(botBtn(0, lf.id > 0 ? 3 : 2).x + 10, BOT_Y + 20); return; }
      if (k == KY_TAB) { lfField = (lfField + (shift ? 7 : 1)) % 8; showKeys(KB_LOGF, lfFields[lfField].label, lfFields[lfField].text); kbFresh = true; return; }
      if (ch && ch != ' ') {                          // typing starts the box from scratch
        char one[2] = {ch, 0};
        showKeys(KB_LOGF, lfFields[lfField].label, one);
        return;
      }
      return;
    case PG_LOG:
      if (k == KY_LEFT || k == KY_PGUP) { if (logOffset > 0) logList(logOffset - LOG_PAGE); }
      else if (k == KY_RIGHT || k == KY_PGDN) { if (logTotal > logOffset + LOG_PAGE) logList(logOffset + LOG_PAGE); }
      else if (ch && ch != ' ' && !repeat) { char one[2] = {ch, 0}; showKeys(KB_LOGQ, "Show contacts whose call contains:", one); }
      return;
    case PG_MAIN: if (digiKey(k, ch, ctrl)) return; break;   // a digital text mode: typing goes to its line
    default: return;
  }
  // the main screen
  if (k == KY_LEFT || k == KY_RIGHT) { knobTurn(k == KY_RIGHT ? (shift ? 10 : 1) : (shift ? -10 : -1)); return; }
  if (k == KY_UP || k == KY_DOWN) {                 // the tuning step, bigger or smaller
    int i = 0;
    while (i < NSTEPS && STEPS[i] != tuneStep) i++;
    if (i >= NSTEPS) i = 0;
    i = k == KY_UP ? min(i + 1, NSTEPS - 1) : max(i - 1, 0);
    tuneStep = STEPS[i];
    dSub = true;
    drawFreq();
    return;
  }
  if (k == KY_PGUP || k == KY_PGDN) {               // the next band up or down
    if (locked) return;
    int b = bandIndex(rig.freq);
    if (b < 0) { b = 0; while (b < NBANDS - 1 && BANDS[b].def < rig.freq) b++; if (k == KY_PGDN && b > 0) b--; }
    else b = k == KY_PGUP ? min(b + 1, NBANDS - 1) : max(b - 1, 0);
    bandSelect(b);
    return;
  }
  if (repeat) return;
  if (k == KY_TAB) { closePanel(); scopeRedraw = true; pageIdx = (pageIdx + 1) % nPages(); drawTiles(); return; }
  if (isdigit((unsigned char)ch) || ch == '.') { closePanel(); showFreqPad(); freqPadKey(k, ch); return; }
  switch (toupper((unsigned char)(ch ? ch : keyChar(k, false)))) {   // Ctrl+letter too (the text modes type)
    case 'B': closePanel(); showBandSheet(); return;
    case 'M': closePanel(); showModeSheet(); return;
    case 'L': closePanel(); showLogForm(dxCall.c_str()); return;
    case 'S': closePanel(); drawSpotsT5(); return;
    case 'D': closePanel(); drawDecodesT5(); return;
    case 'C': closePanel(); if (S.solar && !solar.ok) solarWant = true; drawCondT5(); return;
    case 'H': closePanel(); drawHeardT5(); return;
    case 'F': closePanel(); showFreqPad(); return;
    case 'K': knobLock(); return;
  }
}

void keyboardPoll() {
#ifdef ESP_PLATFORM
  bool any = false;
  while (uk::keyTail != uk::keyHead) {
    uint16_t key = uk::keyQ[uk::keyTail];
    uk::keyTail = (uk::keyTail + 1) % 32;
    any = true;
    if (dimmedNow) { wakeScreen(); continue; }    // the first key only wakes the screen
    lastTouchAt = millis();
    keyPress(key, false);
  }
  // a held key repeats: tuning, the step, the band, Backspace
  static uint32_t repAt = 0;
  uint16_t h = uk::keyHeld;
  uint16_t hk = h & 0xFF;
  bool rep = hk == KY_LEFT || hk == KY_RIGHT || hk == KY_UP || hk == KY_DOWN || hk == KY_BKSP || hk == KY_PGUP || hk == KY_PGDN;
  if (any || !rep) { repAt = millis(); return; }
  if (millis() - uk::keyHeldAt > 450 && millis() - repAt > 70) { repAt = millis(); lastTouchAt = millis(); keyPress(h, true); }
#endif
}
}  // namespace t5
namespace t5 {
Btn btnPtt = {604, 12, 180, TOP_H - 24, "TALK"};
int freqX() { return S.audio ? 800 : 600; }
Btn btnSet = {408, 12, 180, TOP_H - 24, "MENU"};
Btn btnBand = {16, 12, 180, TOP_H - 24, "BAND"}, btnMode = {212, 12, 180, TOP_H - 24, "MODE"};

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

// where each digit of the frequency sits, so a tap on one makes it the tuning step (like the CYD)
struct FreqDigit { int16_t x0, x1; uint32_t place; };
FreqDigit fdig[10];
int nFdig = 0;

void drawFreq() {
  tft.fillRect(freqX(), 0, W - freqX(), TOP_H, BG);
  char f[24];
  uint32_t hz = rig.freq;
  snprintf(f, sizeof f, "%lu.%03lu.%03lu", (unsigned long)(hz / 1000000), (unsigned long)(hz / 1000 % 1000), (unsigned long)(hz % 1000));
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextSize(2);
  tft.setTextColor(locked ? DIM : TEXT, BG);
  tft.setTextDatum(middle_left);
  int x = W - 24 - tft.textWidth(f);
  uint32_t place = 1;
  for (const char* p = f; *p; p++) if (isdigit((unsigned char)*p)) place *= 10;
  place /= 10;
  nFdig = 0;
  for (const char* p = f; *p; p++) {
    char c[2] = {*p, 0};
    int w = tft.textWidth(c);
    tft.drawString(c, x, TOP_H / 2 + 4);
    if (isdigit((unsigned char)*p)) {
      if (nFdig < 10) fdig[nFdig++] = {(int16_t)x, (int16_t)(x + w), place};
      if (place == tuneStep) tft.fillRect(x + 3, TOP_H - 9, w - 6, 5, ACCENT);
      place /= 10;
    }
    x += w;
  }
  tft.setTextSize(1);
  shownFreq = hz;
}

void drawButtons();

// a tap on the frequency: the digit under it becomes the tuning step
bool freqDigitPress(int x, int y) {
  if (y >= TOP_H || x < freqX() || !nFdig) return false;
  int best = -1, bestD = 1 << 30;
  for (int i = 0; i < nFdig; i++) {
    int mid = (fdig[i].x0 + fdig[i].x1) / 2, d = abs(x - mid);
    if (d < bestD) { bestD = d; best = i; }
  }
  if (best < 0 || bestD > 60) return true;      // on the frequency but not near a digit
  if (fdig[best].place > 1000000) return true;  // steps of 10 MHz and up aren't useful
  tuneStep = fdig[best].place;
  dSub = true;                                  // the STEP badge
  drawFreq();
  drawButtons();
  return true;
}

void drawTop() {
  tft.fillRect(0, 0, freqX(), TOP_H, BG);
  int b = bandIndex(rig.freq);
  drawBtn(btnBand, b >= 0 ? BANDS[b].name : "--", false);
  drawBtn(btnMode, modeLabel(curMode()), false);
  drawBtn(btnSet, "SETUP", false);
  bool air = webAudioKeyed() || (hpsdrMode() && rig.ptt);
  if (S.audio) drawBtn(btnPtt, air ? "ON AIR" : (hpsdrMode() && isCwMode() ? "KEY" : "PTT"), pttHeld || air);
  drawFreq();
}

int spkBtnX0 = -1, spkBtnX1 = -1;                 // the status line's speaker volume button
void drawStatus() {
  const int y = TOP_H;
  tft.fillRect(0, y, W, STAT_H, BG);
  tft.drawFastHLine(0, y + STAT_H - 1, W, EDGE);
  uint16_t dot;
  const char* lbl;
  if (DEMO_MODE) { dot = AMBER; lbl = "DEMO"; }
  else if (rig.online) {
    static char l[40];
    snprintf(l, sizeof l, "LINKED TO %s", hpsdrMode() ? hp::boardName : "jeSDR");
    dot = GREEN; lbl = l;
  }
  else { dot = RED; lbl = WiFi.status() == WL_CONNECTED ? "NO RIG" : (wifiStuck ? "WI-FI STUCK: RESTART" : "NO WI-FI"); }
  tft.fillCircle(28, y + STAT_H / 2, 9, dot);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(middle_left);
  tft.setTextColor(DIM, BG);
  int x = 48 + tft.drawString(lbl, 48, y + STAT_H / 2) + 30;
  if (guardAt && millis() - guardAt < 6000) {          // a refused transmission, or the SWR guard
    tft.setTextColor(RED, BG);
    x += tft.drawString(guardMsg, x, y + STAT_H / 2) + 30;
  }
  if (logToastAt && millis() - logToastAt < 10000) {   // jeSDR logged an FT8 contact
    tft.setTextColor(GREEN, BG);
    x += tft.drawString(logToast, x, y + STAT_H / 2) + 30;
  }
  spkBtnX0 = spkBtnX1 = -1;
  if (S.audio) {                                       // the speaker: its volume, one tap to change it
    char v[16];
    snprintf(v, sizeof v, "SPKR %d%%", (int)spkVol());
    uint16_t c = webAudioPlaying() ? GREEN : AMBER;
    int w = tft.textWidth(v) + 28;
    bool open = panelCtl == C_VOL;
    if (open) tft.fillRoundRect(x - 12, y + 6, w, STAT_H - 12, 10, c);
    else tft.drawRoundRect(x - 12, y + 6, w, STAT_H - 12, 10, c);
    tft.setTextColor(open ? BG : c, open ? c : BG);
    tft.drawString(v, x + 2, y + STAT_H / 2);
    spkBtnX0 = x - 12; spkBtnX1 = x - 12 + w;
    x += w + 20;
  }
#ifdef ESP_PLATFORM
  if (uk::state) {                                     // the USB knob
    static const char* const US[] = {"", "KNOB", "USB: NO VOLUME KEYS", "USB HOST ERROR", "USB: STARTING", "MOUSE",
                                     "KEYBOARD", "KEYBOARD + MOUSE", "ETHERNET"};
    tft.setTextColor(uk::state == 1 || uk::state >= 5 ? GREEN : (uk::state == 3 ? RED : AMBER), BG);
    x += tft.drawString(US[uk::state], x, y + STAT_H / 2) + 30;
  }
#endif
  char b[48];
  if (locked) { tft.setTextColor(AMBER, BG); x += tft.drawString("VFO LOCKED", x, y + STAT_H / 2) + 30; }
  snprintf(b, sizeof b, "STEP %s", stepShort(tuneStep).c_str());
  tft.setTextColor(ACCENT, BG);
  x += tft.drawString(b, x, y + STAT_H / 2) + 30;
  if (hpsdrMode()) {                                   // the display's own split, RIT, XIT
    tft.setTextColor(AMBER, BG);
    if (CTL[C_SPLIT].on && splitTxHz) { snprintf(b, sizeof b, "SPLIT TX %.2f", splitTxHz / 1000.0); x += tft.drawString(b, x, y + STAT_H / 2) + 30; }
    if (ritNow()) { snprintf(b, sizeof b, "RIT %+d", ritNow()); x += tft.drawString(b, x, y + STAT_H / 2) + 30; }
    if (xitNow()) { snprintf(b, sizeof b, "XIT %+d", xitNow()); x += tft.drawString(b, x, y + STAT_H / 2) + 30; }
  }
  if (supplyOk) {
    snprintf(b, sizeof b, "%.1f V  %.1f A", (float)supplyV, (float)supplyA);
    tft.setTextColor(supplyV < 11.5f ? RED : (supplyV < 12.2f ? AMBER : DIM), BG);
    x += tft.drawString(b, x, y + STAT_H / 2) + 30;
  }
  int lvl = M5.Power.getBatteryLevel();
  if (lvl >= 0 && lvl <= 100) {
    bool chg = M5.Power.isCharging();
    snprintf(b, sizeof b, chg ? "BAT %d%% CHG" : "BAT %d%%", lvl);
    tft.setTextColor(chg ? GREEN : (lvl < 15 ? RED : (lvl < 30 ? AMBER : DIM)), BG);
    x += tft.drawString(b, x, y + STAT_H / 2) + 30;
  }
  if (WiFi.status() == WL_CONNECTED) {
    tft.setTextColor(DIM, BG);
    x += tft.drawString(WiFi.localIP().toString().c_str(), x, y + STAT_H / 2) + 30;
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

// While transmitting: a power bar (0 to TX_MAX_WATTS) and an SWR bar (1 to 3) in place of the S-meter.
bool shownPtt = false;
void drawTxMeter() {
  const int y = TOP_H + STAT_H, x0 = 24, bh = 26, gap = 40;
  const int pw = (W - 300 - gap) * 3 / 5, sx = x0 + pw + gap, sw = W - 300 - pw - gap;
  tft.fillRect(0, y, W, MTR_H, BG);
  tft.setFont(&fonts::FreeSans9pt7b);
  tft.setTextDatum(bottom_center);
  // power
  float w = rig.watts < 0 ? 0 : rig.watts;
  tft.drawRect(x0, y + 22, pw, bh, EDGE);
  int pf = (int)(constrain(w / (float)TX_MAX_WATTS, 0.0f, 1.0f) * (pw - 2));
  if (pf > 0) tft.fillRect(x0 + 1, y + 23, pf, bh - 2, RED);
  tft.setTextColor(DIM, BG);
  for (int i = 0; i <= 4; i++) {
    char b[8];
    snprintf(b, sizeof b, i == 4 ? "%dW" : "%d", TX_MAX_WATTS * i / 4);
    int lx = x0 + (pw - 1) * i / 4;
    tft.setTextDatum(i == 0 ? bottom_left : (i == 4 ? bottom_right : bottom_center));
    tft.drawString(b, lx, y + 20);
  }
  // SWR, 1 to 3 (higher fills the bar)
  float r = rig.swr;
  tft.drawRect(sx, y + 22, sw, bh, EDGE);
  if (r >= 1.0f) {
    int sf = (int)(constrain((r - 1.0f) / 2.0f, 0.0f, 1.0f) * (sw - 2));
    if (sf > 0) tft.fillRect(sx + 1, y + 23, sf, bh - 2, r > 2.0f ? RED : (r > 1.5f ? AMBER : GREEN));
  }
  static const char* const SL[5] = {"SWR 1", "1.5", "2", "2.5", "3"};
  for (int i = 0; i <= 4; i++) {
    tft.setTextDatum(i == 0 ? bottom_left : (i == 4 ? bottom_right : bottom_center));
    tft.setTextColor(i >= 2 ? AMBER : DIM, BG);
    tft.drawString(SL[i], sx + (sw - 1) * i / 4, y + 20);
  }
  // the readout: watts and SWR
  char b[24];
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextDatum(middle_left);
  if (rig.watts >= 0) snprintf(b, sizeof b, "%.0f W", rig.watts); else snprintf(b, sizeof b, "TX");
  tft.setTextColor(RED, BG);
  int tx = W - 300 + 24 + 30;
  int tw = tft.drawString(b, tx, y + 35);
  tft.setFont(&fonts::FreeSansBold12pt7b);
  if (r > 0) snprintf(b, sizeof b, "SWR %.1f", r); else snprintf(b, sizeof b, "SWR --");
  tft.setTextColor(r > 2.0f ? RED : (r > 1.5f ? AMBER : TEXT), BG);
  tft.drawString(b, tx + tw + 16, y + 35);
}

bool digiLayout();                                // (ui_tab5/digi.h)
void drawMeter() {
  shownPtt = rig.ptt;
  if (digiLayout() && isFtxMode()) {               // FTx: the slot map has this row (power and SWR
    shownDb = rig.strengthOk ? rig.strength : DB_MIN;   // show in its station box while you transmit)
    return;
  }
  if (rig.ptt) { drawTxMeter(); shownDb = -999; return; }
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

void drawButtons() {
  if (ftxLayout()) return;                        // FTx: the tiles are there
  tft.fillRect(0, H - BTN_H, W, BTN_H, BG);
  drawBtn(btnDn, "DOWN", pressed == &btnDn);
  drawBtn(btnFrq, "123", pressed == &btnFrq);
  drawBtn(btnLck, locked ? "LOCKED" : "LOCK", locked);
  drawBtn(btnLog, "+QSO", false);
  char sp[12];
  snprintf(sp, sizeof sp, "%lu kHz", (unsigned long)(SPANS[S.spanIdx] / 1000));
  drawBtn(btnSpn, sp, pressed == &btnSpn);
  drawBtn(btnUp, "UP", pressed == &btnUp);
}

void drawAll() {
  page = PG_MAIN;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTop(); drawStatus(); drawMeter(); drawTiles();
  if (!ftxLayout()) drawButtons();               // FTx: no button row (its tiles are there)
  tft.endWrite();
  dirty = false;
  scopeRedraw = true;
}

void tuneBy(int dir) {
  if (locked || !rig.freq) return;
  uint32_t f = rig.freq + (int32_t)dir * (int32_t)tuneStep;
  f = f / tuneStep * tuneStep;
  setFreq(f);
}

void onPress(int x, int y) {
  pressed = nullptr;
  if (setupPress(x, y)) return;               // SETUP, the Wi-Fi list or the keyboard is showing
  if (inBtn(btnSet, x, y)) { drawSetup(); return; }
  if (S.audio && inBtn(btnPtt, x, y)) { pressed = &btnPtt; pttPress(); drawTop(); dSub = true; return; }
  if (inBtn(btnBand, x, y)) { showBandSheet(); return; }
  if (inBtn(btnMode, x, y)) { showModeSheet(); return; }
  if (spkBtnX0 >= 0 && y >= TOP_H && y < TOP_H + STAT_H && x >= spkBtnX0 - 10 && x < spkBtnX1 + 10) {
    if (panelCtl == C_VOL) { closePanel(); scopeRedraw = true; }   // the speaker volume, from any page
    else { closePanel(); openPanel(C_VOL); }
    dSub = true;
    return;
  }
  if (tilesPress(x, y)) return;
  if (ftxLayout()) {                              // FTx: the slot map and panels, down to the tiles; no buttons
    if (panelCtl < 0 && y >= TOP_H + STAT_H && y < tileY()) digiPress(x, y);
    else if (y >= TOP_H && y < TOP_H + STAT_H && x > W - 320) drawCondT5();
    return;
  }
  if (digiLayout() && panelCtl < 0 && y >= DG_Y && y < SC_Y + SC_H) { digiPress(x, y); return; }   // the digital panels
  if (freqDigitPress(x, y)) return;
  if (y >= TOP_H && y < TOP_H + STAT_H && x > W - 320) { drawCondT5(); return; }   // the clock: conditions
  if (inBtn(btnDn, x, y)) pressed = &btnDn;
  else if (inBtn(btnLog, x, y)) { closePanel(); showLogForm(dxCall.c_str()); return; }
  else if (inBtn(btnSpn, x, y)) pressed = &btnSpn;
  else if (inBtn(btnFrq, x, y)) { if (!locked) showFreqPad(); return; }
  else if (inBtn(btnLck, x, y)) { locked = !locked; dSub = true; drawButtons(); drawTop(); drawFreq(); return; }
  else if (inBtn(btnUp, x, y)) pressed = &btnUp;
  if (pressed == &btnDn) tuneBy(-1);
  else if (pressed == &btnUp) tuneBy(1);
  else if (pressed == &btnSpn) {
    S.spanIdx = nextSpan(S.spanIdx);
    saveSettings();
  }
  if (pressed) drawButtons();
}

void handleTouch() {
  T5Touch t = t5ReadTouch();
  if (!t.down && mouseLeftDown()) { t.down = true; t.x = curX; t.y = curY; t.size = 1; }   // the mouse's left button
  uint32_t now = millis();
  if (t.down) {

    if (!downNow) {
      downNow = true;
      if (touchWakes()) { pressed = nullptr; return; }  // the first touch on a dimmed screen only wakes it
      pressAt = repeatAt = now;
      if (touches < 12) { touches++; Serial.printf("[touch] press at %d,%d size %d\n", t.x, t.y, t.size); }
      if (page == PG_MAIN && panelCtl >= 0 && panelTouch(t.x, t.y, true)) {}
      else if (page == PG_MAIN && inScope(t.y)) scopePress(t.x, t.y);
      else onPress(t.x, t.y);
    } else if (page == PG_MAIN && (pressed == &btnDn || pressed == &btnUp) && now - pressAt > 450 && now - repeatAt > 90) {
      repeatAt = now;                         // hold to keep tuning
      tuneBy(pressed == &btnDn ? -1 : 1);
    }
    if (scDown) scopeMove(t.x);
    else if (page == PG_MAIN && panelCtl >= 0) panelTouch(t.x, t.y, false);
    lastX = t.x;
  } else if (downNow) {
    downNow = false;
    if (scDown) scopeRelease(lastX);
    if (pressed == &btnPtt) { pttRelease(); pressed = nullptr; drawTop(); dSub = true; }
    if (pressed) { pressed = nullptr; drawButtons(); }
  }
}
}  // namespace t5

// ---- core/ui_api.h ----
void splash(const char* line) {
  using namespace t5;
  tft.fillScreen(BG);
  const int lw = 560, lh = 267, y = 90;           // the jeSDR logo (core/logo.h); night: a red title
  tft.setTextDatum(middle_center);
  if (!nightT5) tft.drawPng(LOGO_T5, sizeof LOGO_T5, (W - lw) / 2, y);
  else {
    tft.setTextColor(ACCENT, BG);
    tft.setFont(&fonts::FreeSansBold24pt7b);
    tft.setTextSize(2);
    tft.drawString("jeSDR", W / 2, y + lh / 2);
    tft.setTextSize(1);
  }
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextColor(DIM, BG);
  tft.drawString("companion display", W / 2, y + lh + 40);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.drawString((String(BOARD_NAME) + "  v" + FW_VERSION).c_str(), W / 2, y + lh + 84);
  tft.setTextColor(TEXT, BG);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.drawString(line, W / 2, y + lh + 150);
}

bool uiRigPollAllowed() { return true; }
void showSetup() { t5::drawSetup(); }
void redrawCurrentScreen() { if (t5::page == t5::PG_SETUP) t5::drawSetup(); else if (t5::page == t5::PG_MAIN) t5::dirty = true; }
void applyRotation() { M5.Display.setRotation(S.rot == 1 ? 1 : 3); t5::dirty = true; }   // landscape either way up
void startCalibration() {}                    // capacitive: nothing to calibrate
void uiWaterfallReset() { t5::specInit = false; }
uint8_t brightLevel() { return (uint8_t)(BRIGHT_PCT[S.bright] * 255 / 100); }
void wakeScreen() { t5::lastTouchAt = millis(); t5::dimmedNow = false; M5.Display.setBrightness(brightLevel()); }
// ---- a KY-040 (or similar) rotary encoder on the side ExtPort1 terminal block ----
// Default pins: A (CLK) G49, B (DT) G50, button (SW) G1; + to 3V3, GND to GND. Switched on, and
// the pins changed, on the web page (Tuning knob). It works like the USB knob: turn to tune or
// adjust the open control, press for the next tuning step, hold to lock the VFO.
const uint8_t KNOB_DIV[] = {4, 2, 1};           // encoder steps per click: full, half, quarter-step
volatile int32_t knobRaw = 0;
volatile uint8_t knobAB = 0;
int8_t knobPinA = -1, knobPinB = -1, knobPinSw = -1;
bool knobOn = false;

void IRAM_ATTR knobIsr() {
  static const int8_t T[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t ab = (uint8_t)((digitalRead(knobPinA) << 1) | digitalRead(knobPinB));
  knobAB = (uint8_t)(((knobAB << 2) | ab) & 0x0F);
  knobRaw += T[knobAB];
}

// Is this ESP32-P4 GPIO free on the Tab5? (M5Stack's pin map: the radio link, I2C, audio, RS485,
// microSD, display, camera, USB and serial pins are taken.)
bool knobPinFree(int p, char* why, int cap) {
  if (p < 0) { snprintf(why, cap, "pin not set"); return false; }
  if (p > 54) { snprintf(why, cap, "GPIO %d doesn't exist", p); return false; }
  static const int8_t USED[] = {8, 9, 10, 11, 12, 13, 14, 15,          // the ESP32-C6 (Wi-Fi)
                                20, 21, 34,                            // RS485
                                22, 23,                                // backlight, touch interrupt
                                24, 25,                                // USB
                                26, 27, 28, 29, 30,                    // audio
                                31, 32,                                // internal I2C
                                35, 36, 37, 38,                        // boot strap, camera, serial
                                39, 40, 41, 42, 43, 44};               // microSD
  for (int8_t u : USED) if (u == p) { snprintf(why, cap, "GPIO %d is used inside the Tab5", p); return false; }
  return true;
}

void knobEnd() {
  if (knobOn) { detachInterrupt(knobPinA); detachInterrupt(knobPinB); }
  knobOn = false;
}

void knobBegin() {
  knobEnd();
  knobMsg[0] = 0;
  if (!S.knob) return;
  char why[48];
  int pins[3] = {S.knA, S.knB, S.knSw};
  for (int i = 0; i < 3; i++) {
    if (i == 2 && pins[i] < 0) continue;          // the push button is optional
    if (!knobPinFree(pins[i], why, sizeof why)) { snprintf(knobMsg, sizeof knobMsg, "%s: %s", i == 0 ? "A" : (i == 1 ? "B" : "button"), why); return; }
    for (int j = 0; j < i; j++) if (pins[j] == pins[i]) { snprintf(knobMsg, sizeof knobMsg, "GPIO %d is set twice", pins[i]); return; }
  }
  knobPinA = S.knA; knobPinB = S.knB; knobPinSw = S.knSw;
  pinMode(knobPinA, INPUT_PULLUP);
  pinMode(knobPinB, INPUT_PULLUP);
  if (knobPinSw >= 0) pinMode(knobPinSw, INPUT_PULLUP);
  knobAB = (uint8_t)((digitalRead(knobPinA) << 1) | digitalRead(knobPinB));
  knobRaw = 0;
  attachInterrupt(knobPinA, knobIsr, CHANGE);
  attachInterrupt(knobPinB, knobIsr, CHANGE);
  knobOn = true;
  snprintf(knobMsg, sizeof knobMsg, "on: A %d, B %d, button %d", knobPinA, knobPinB, knobPinSw);
  Serial.printf("[knob] %s\n", knobMsg);
}

namespace t5 {
void knobPollT5() {
  if (!knobOn) return;
  int div = KNOB_DIV[S.knDiv];
  noInterrupts();
  int32_t raw = knobRaw;
  int32_t clicks = raw / div;
  knobRaw = raw - clicks * div;
  interrupts();
  if (S.knRev) clicks = -clicks;
  if (clicks) {
    lastTouchAt = millis();
    if (dimmedNow) wakeScreen();                  // the first turn only wakes the screen
    else knobTurn(clicks);
  }
  if (knobPinSw < 0) return;                      // the button: short press = next step, hold = LOCK
  static bool down = false, held = false;
  static uint32_t changedAt = 0, downAt = 0;
  bool now = digitalRead(knobPinSw) == LOW;
  uint32_t t = millis();
  if (now != down && t - changedAt > 30) {
    changedAt = t;
    down = now;
    if (down) { downAt = t; held = false; lastTouchAt = t; if (dimmedNow) { wakeScreen(); held = true; } }
    else if (!held) knobNextStep();
  }
  if (down && !held && t - downAt > 700) { held = true; knobLock(); }
}
}  // namespace t5
void updateLed() { dSub = true; }             // the status dot stands in for an LED


void sendScreenSerial() {
  t5::cursorOffForShot();                       // no mouse pointer in the picture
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
  t5::cursorOffForShot();                       // no mouse pointer in the picture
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
  if (S.rot != 1 && S.rot != 3) S.rot = 3;     // landscape, or landscape flipped (the default)
  M5.Display.setRotation(S.rot);
  t5::applyNightT5(S.night);
  M5.Display.setBrightness(brightLevel());
  Serial.printf("[boot] Tab5 screen %dx%d (M5Unified, board %d)\n", M5.Display.width(), M5.Display.height(), (int)M5.getBoard());
  if (!DEMO_MODE && S.audio) webAudioBegin();
#ifdef ESP_PLATFORM
  uk::begin();                                 // the USB-A port: a volume knob
#endif
#ifdef ESP_PLATFORM
  if (!maint) knobBegin();                     // a wired KY-040, if it is switched on
#endif
  if (!DEMO_MODE) {
    splash(wifiConfigured() ? ("Connecting to " + S.ssid).c_str() : "Wi-Fi is not set up yet");
    coreStartNetwork();
  }
  screen = SCR_MAIN;
  t5::scopeBegin();
  if (!DEMO_MODE && !wifiConfigured()) t5::drawSetup();     // first start: straight to SETUP
  else t5::drawAll();
}

void uiLoopInner();
uint32_t uiLoops = 0, uiSlowest = 0, uiBusyUs = 0;   // the screen loop, for the log
void uiLoop() {
  uint32_t t0 = micros();
  uiLoopInner();
  t5::cursorUpdate();                             // the mouse pointer, on top
  uint32_t d = micros() - t0;                     // (includes the loop's own 2 ms pause)
  uiLoops++; uiBusyUs += d;
  if (d > uiSlowest) uiSlowest = d;
}
void uiLoopInner() {
  M5.update();
  t5::mousePoll();
  t5::keyboardPoll();
  checkRadioUpdate();
  t5::handleTouch();
  if (webAudioPoll()) dSub = true;
  if (themeDirty) { themeDirty = false; t5::applyNightT5(S.night); M5.Display.setBrightness(brightLevel()); redrawCurrentScreen(); }
  if (supplyDirty) { supplyDirty = false; dSub = true; }
  static uint32_t toastOn = 0, toastOff = 0;      // "Logged K1ABC" on the status line, then off again
  if (logToastAt && logToastAt != toastOn) { toastOn = logToastAt; dSub = true; }
  if (logToastAt && logToastAt != toastOff && millis() - logToastAt > 10000) { toastOff = logToastAt; dSub = true; }
  static uint32_t dimAt = 0;
  if (millis() - dimAt > 1000) { dimAt = millis(); t5::dimPollT5(); }
  if (volSaveAt && millis() - volSaveAt > 2000) { volSaveAt = 0; saveSettings(); }
  t5::usbKnobPoll();
  t5::knobPollT5();
  if (otaDirty) { otaDirty = false; if (t5::page == t5::PG_SETUP) t5::drawSetup(); }
  if (relayoutDirty) { relayoutDirty = false; if (t5::page == t5::PG_MAIN) t5::dirty = true; }
  if (t5::page != t5::PG_MAIN) {               // SETUP, the Wi-Fi list or the keyboard
    static uint32_t at = 0;
    if (millis() - at > 1000) { at = millis(); t5::setupPoll(); }
    t5::screensPoll();
    dHeader = dSub = dMeter = false;
    delay(2);
    return;
  }
  if (t5::dirty) { t5::drawAll(); dHeader = dSub = dMeter = false; return; }
  if (panelCtl >= 0 && millis() - panelTouched > 8000) { closePanel(); t5::scopeRedraw = true; }
  static int lastFam = -1;
  if (modeFamily() != lastFam) {               // new tiles; the speaker takes this mode's volume
    if (lastFam == 3 || modeFamily() == 3) t5::dirty = true;   // into or out of FTx: the tiles move
    lastFam = modeFamily();
    updateIqWanted();                           // FTx needs no IQ stream (no waterfall)
    pageIdx = 0;
    if (panelCtl != C_VOL) { closePanel(); t5::scopeRedraw = true; }   // the speaker panel stays open
    speakerVolSync();
    if (panelCtl == C_VOL) dPanel = true;
    dCtl = true;
  }
  if (ctlTciDirty) { ctlTciDirty = false; dCtl = true; if (panelCtl >= 0) dPanel = true; }
  {                                             // the status line's speaker button follows the volume
    static int shownVol = -1, shownOpen = -1;
    int v = S.audio ? (int)spkVol() : -1, o = panelCtl == C_VOL;
    if (v != shownVol || o != shownOpen) { shownVol = v; shownOpen = o; dSub = true; }
  }
  if (jmodeChanged) { jmodeChanged = false; dHeader = dSub = dCtl = true; }
  if (panelCtl >= 0) { if (dPanel) t5::drawPanel(); }
  else t5::scopePoll();
  if (dCtl) { dCtl = false; tft.startWrite(); t5::drawTiles(); tft.endWrite(); }
  tft.startWrite();
  if (dHeader || rig.freq != t5::shownFreq) { dHeader = false; t5::drawTop(); }
  if (dMeter || rig.ptt != t5::shownPtt || (!rig.ptt && (rig.strengthOk ? rig.strength : DB_MIN) != t5::shownDb)) { dMeter = false; t5::drawMeter(); }
  static uint32_t lastSec = 0;
  if (millis() - lastSec > 1000) { lastSec = millis(); dSub = true; speakerVolSync(); if (cwOn) dCtl = true; }
  static bool lastKeyed = false;
  if (S.audio && webAudioKeyed() != lastKeyed) { lastKeyed = webAudioKeyed(); dHeader = true; }
  if (dSub) { dSub = false; t5::drawStatus(); }
  if (sfiNow() != t5::shownSfi) { t5::shownSfi = sfiNow(); dCtl = true; }   // new solar figures: the CONDITIONS tile
  tft.endWrite();
  static uint32_t logAt = 0;
  if (millis() - logAt > 10000) {
    logAt = millis();
    if (t5Dropped) { Serial.printf("[touch] last 10 s: %lu edge or palm contacts ignored\n", (unsigned long)t5Dropped); t5Dropped = 0; }
    if (uiLoops) Serial.printf("[ui] %lu screen passes/s, average %lu ms, slowest %lu ms\n", (unsigned long)(uiLoops / 10),
                               (unsigned long)(uiBusyUs / uiLoops / 1000), (unsigned long)(uiSlowest / 1000));
    if (t5::scRows) Serial.printf("[ui] scope: %lu rows/s, spectrum %lu ms + to the screen %lu ms a row\n", (unsigned long)(t5::scRows / 10),
                                  (unsigned long)(t5::scDrawUs / t5::scRows / 1000), (unsigned long)(t5::scPushUs / t5::scRows / 1000));
    t5::scRows = t5::scDrawUs = t5::scPushUs = 0;
    uiLoops = uiSlowest = uiBusyUs = 0;
  }
  delay(2);
}
