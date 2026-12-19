// Tuning knob (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Tuning knob: a rotary encoder (KY-040 or similar) on spare GPIOs
// ============================================================================
// Turn: tune by the current step (faster spins take bigger strides), or adjust the control
// whose panel is open. Press: next tuning step (10 Hz, 100 Hz, 1 kHz, 10 kHz). Hold: LOCK.
const uint8_t KNOB_DIV[] = {4, 2, 1};       // encoder steps per click: full, half, quarter-step encoders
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

// Is this GPIO free for the knob on this board? Display, touch, flash and serial pins aren't.
// Status LED pins may be taken: the LED then stops using them.
bool knobPinFree(int p, char* why, int cap) {
  if (p < 0) { snprintf(why, cap, "pin not set"); return false; }
  static const int8_t USED[] = {
#if HAL_KIND == HAL_SPI
    LCD_SCLK, LCD_MOSI, LCD_MISO, LCD_CS, LCD_DC, LCD_RST, LCD_BL,
#endif
#if defined(TOUCH_XPT_SEP)
    25, 32, 39, 33, 36,
#endif
#if defined(TOUCH_CS)
    TOUCH_CS,
#endif
#if defined(TP_SDA)
    TP_SDA, TP_SCL, TP_RST, TP_INT,
#endif
#if defined(CONFIG_IDF_TARGET_ESP32)
    1, 3, 6, 7, 8, 9, 10, 11,                     // serial, flash
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
    19, 20, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37,   // USB, flash and PSRAM
#endif
  };
  for (int8_t u : USED) if (u >= 0 && u == p) { snprintf(why, cap, "GPIO %d is used by the display or touch", p); return false; }
#if defined(CONFIG_IDF_TARGET_ESP32)
  if (p > 39 || p == 20 || p == 24 || (p >= 28 && p <= 31)) { snprintf(why, cap, "GPIO %d doesn't exist", p); return false; }
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  if (p > 48 || (p >= 22 && p <= 25)) { snprintf(why, cap, "GPIO %d doesn't exist", p); return false; }
#endif
  return true;
}

void knobEnd() {
  if (knobOn) {
    detachInterrupt(knobPinA);
    detachInterrupt(knobPinB);
  }
  knobOn = false;
  halLedBlocked = 0;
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
#if defined(LED_RGB3)
  for (int p : pins) if (p == LED_R || p == LED_G || p == LED_B) halLedBlocked |= 1ULL << p;   // the knob wins
#endif
  // input-only pins (34-39 on the ESP32) have no pull-up: the encoder module must have its own
  pinMode(knobPinA, INPUT_PULLUP);
  pinMode(knobPinB, INPUT_PULLUP);
  if (knobPinSw >= 0) pinMode(knobPinSw, INPUT_PULLUP);
  knobAB = (uint8_t)((digitalRead(knobPinA) << 1) | digitalRead(knobPinB));
  knobRaw = 0;
  attachInterrupt(knobPinA, knobIsr, CHANGE);
  attachInterrupt(knobPinB, knobIsr, CHANGE);
  knobOn = true;
  snprintf(knobMsg, sizeof knobMsg, "on: A %d, B %d, button %d", knobPinA, knobPinB, knobPinSw);
}

String knobRowText() {
  if (S.knA < 0 || S.knB < 0) return "set pins on web page";
  if (!S.knob) return "Off";
  if (!knobOn) return "pin problem: see web page";
  return "On";
}

// tune by n steps of the current step, snapping to it first (like the TUNE buttons)
void knobTune(int n) {
  if (locked || !n || !rig.freq) return;
  int64_t f = rig.freq, st = tuneStep;
  int64_t base = (f / st) * st;
  if (f != base) { f = n > 0 ? base + st : base; n += n > 0 ? -1 : 1; }
  f += (int64_t)n * st;
  setFreq((uint32_t)constrain(f, (int64_t)100000, (int64_t)60000000));
}

void knobPoll() {
  if (!knobOn) return;
  int div = KNOB_DIV[S.knDiv];
  noInterrupts();
  int32_t raw = knobRaw;
  int32_t clicks = raw / div;
  knobRaw = raw - clicks * div;
  interrupts();
  if (S.knRev) clicks = -clicks;
  if (clicks) {
    lastActivity = millis();
    if (dimmed) { wakeScreen(); clicks = 0; }       // the first turn only wakes the screen
  }
  if (clicks && screen == SCR_MAIN) {
    static uint32_t lastAt = 0;
    uint32_t now = millis();
    if (now - lastAt < 40 && abs(clicks) >= 2) clicks *= 4;   // a fast spin covers more ground
    lastAt = now;
    if (panelCtl >= 0) {                            // the open control's panel
      for (int i = 0; i < abs(clicks) && i < 20; i++) ctlStep(panelCtl, clicks > 0 ? 1 : -1);
      panelTouched = millis();
    } else knobTune(clicks);
  }
  // push button: debounced; short press = next step, hold = LOCK
  if (knobPinSw < 0) return;
  static bool down = false, held = false;
  static uint32_t changedAt = 0, downAt = 0;
  bool now = digitalRead(knobPinSw) == LOW;
  uint32_t t = millis();
  if (now != down && t - changedAt > 30) {
    changedAt = t;
    down = now;
    if (down) { downAt = t; held = false; lastActivity = t; }
    else if (!held && screen == SCR_MAIN) {
      if (dimmed) { wakeScreen(); return; }
      static const uint32_t STEPS[] = {10, 100, 1000, 10000};
      int i = 0;
      while (i < 4 && STEPS[i] != tuneStep) i++;
      tuneStep = STEPS[(i + 1) % 4];
      dHeader = dSub = dTiles = true;
    }
  }
  if (down && !held && t - downAt > 700) {
    held = true;
    wakeScreen();
    if (screen == SCR_MAIN) { locked = !locked; dHeader = dSub = dTiles = true; }
  }
}
