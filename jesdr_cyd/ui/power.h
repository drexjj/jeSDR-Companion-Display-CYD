// Tab5 battery and the Power page (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Tab5 battery (INA226 at 0x41) and the Power page. Method from SteffenLav's qmx-panadapter:
// 2S pack, 6.6 V = 0 % .. 8.3 V = 100 %; charging when the current is below -30 mA, with the
// voltage corrected for the charge current (0.188 ohm + 25 mV); a Tab5 without a battery reads
// an erratic rail, so a swing or step over 1 V, or under 6 V, means "no battery".
// ============================================================================
#if HAL_KIND == HAL_TAB5
namespace batt {
const int ADDR = 0x41;
bool inited = false;
int present = -1, stableN = 0, win[5], winN = 0, winHead = 0;
uint32_t lastMv = 0;
bool battRd16(uint8_t reg, uint16_t& v) {
  uint8_t d[2];
  if (!lgfx::i2c::transactionWriteRead(1, ADDR, &reg, 1, d, 2, 400000).has_value()) return false;
  v = (uint16_t)(d[0] << 8 | d[1]);
  return true;
}
void battTrack(uint32_t mv) {
  uint32_t step = lastMv ? (mv > lastMv ? mv - lastMv : lastMv - mv) : 0;
  bool impossible = step > 1000 || mv < 6000;
  lastMv = mv;
  win[winHead] = mv; winHead = (winHead + 1) % 5; if (winN < 5) winN++;
  if (winN < 3) return;
  int lo = win[0], hi = win[0];
  for (int i = 1; i < winN; i++) { lo = min(lo, win[i]); hi = max(hi, win[i]); }
  if (impossible || hi - lo > 1000) { stableN = 0; present = 0; return; }
  if (winN < 5) return;
  if (present == -1) present = 1;
  else if (present == 0 && ++stableN >= 60) { present = 1; stableN = 0; }
}
}

void battPoll() {                                // once a second, from loop()
  using batt::inited;
  if (!inited) {
    uint8_t cfg[3] = {0x00, 0x05, 0x27};           // average 16, 1.1 ms, continuous
    inited = lgfx::i2c::transactionWrite(1, batt::ADDR, cfg, 3, 400000).has_value();
    if (!inited) return;
  }
  uint16_t bus, sh;
  if (!batt::battRd16(0x02, bus) || !batt::battRd16(0x01, sh)) return;
  int mv = bus * 5 / 4;                            // 1.25 mV per bit
  int ma = (int16_t)sh / 2;                        // 2.5 uV per bit over 5 milliohm
  batt::battTrack(mv);
  bool chg = ma < -30;
  int cmv = chg ? mv - (abs(ma) * 188 / 1000 + 25) : mv;
  int pct = cmv <= 6600 ? 0 : cmv >= 8300 ? 100 : ((cmv - 6600) * 100 + 850) / 1700;
  if (batt::present != 1) pct = -1;
  battMv = mv; battMa = ma;
  if (pct != battPct || chg != battChg) { battPct = pct; battChg = chg; battDirty = true; }
}

// the power-off line of the Tab5's power circuit: IO expander 0x44, output bit 4, pulsed
void tab5PowerOff() {
  for (int i = 0; i < 3; i++) {
    lgfx::i2c::bitOn(1, 0x44, 0x05, 0x10, 100000);  delay(100);
    lgfx::i2c::bitOff(1, 0x44, 0x05, 0x10, 100000); delay(100);
  }
}
void tab5Flush() { halFlush(); }
#else
void battPoll() {}
void tab5PowerOff() {}
void tab5Flush() {}
#endif

Rect powerBtn(int i) {                           // 0 Power off, 1 Restart
  int w = min(220, (L.W - 40) / 2), h = 56, y = L.H - h - 24;
  return {(int16_t)(L.W / 2 - w - 8 + i * (w + 16)), (int16_t)y, (int16_t)w, (int16_t)h};
}

void drawPower() {
  tft.fillScreen(C_BG);
  drawTitleBar("Power", "Close", nullptr);
  tft.setTextDatum(MC_DATUM);
  char b[64];
  int y = TITLE_H + 40;
  tft.setTextColor(C_TEXT, C_BG);
  if (battPct >= 0) snprintf(b, sizeof b, "Battery %d%%%s", battPct, battChg ? ", charging" : "");
  else snprintf(b, sizeof b, "No battery (running from USB)");
  tft.drawString(b, L.W / 2, y, 4);
  tft.setTextColor(C_DIM, C_BG);
  snprintf(b, sizeof b, "%.2f V   %+d mA", battMv / 1000.0f, battMa);
  tft.drawString(b, L.W / 2, y + 36, 2);
  drawButton(powerBtn(0), "turn the Tab5", "Power off");
  drawButton(powerBtn(1), "start again", "Restart");
}

void showPower() {
  screen = SCR_POWER;
  panelCtl = -1;
  drawPower();
}

void onPowerPress(int x, int y) {
  if (y < TITLE_H) { if (x < 72) showMain(); return; }
  if (inRect(x, y, powerBtn(0))) {
    tft.fillScreen(C_BG);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_TEXT, C_BG);
    tft.drawString("Powering off...", L.W / 2, L.H / 2, 4);
    tab5Flush();
    saveSettings();
    delay(300);
    tab5PowerOff();
    delay(1500);                                   // still here: USB power keeps it on
    tft.drawString("Unplug USB to power off", L.W / 2, L.H / 2 + 40, 2);
    tab5Flush();
    delay(2500);
    showPower();
  } else if (inRect(x, y, powerBtn(1))) {
    saveSettings();
    delay(200);
    ESP.restart();
  }
}
