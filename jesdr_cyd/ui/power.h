// Tab5 battery and the Power page (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Tab5 battery (INA226 at 0x41) and the Power page. Method from SteffenLav's qmx-panadapter:
// 2S pack, 6.6 V = 0 % .. 8.3 V = 100 %; charging when the current is below -30 mA, with the
// voltage corrected for the charge current (0.188 ohm + 25 mV); a Tab5 without a battery reads
// an erratic rail, so a swing or step over 1 V, or under 6 V, means "no battery".
// ============================================================================
void battPoll() {}
void tab5PowerOff() {}
void tab5Flush() {}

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
