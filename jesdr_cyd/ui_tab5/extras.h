// M5Stack Tab5 screen: push to talk over jeSDR's web audio, the Power page (battery, power off,
// restart), screen dimming, and over-the-air updates with progress.
// (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
// ---- push to talk: hold the PTT button in the top bar (voice modes, guards apply) ----
bool pttHeld = false;
void pttPress() {
  if (!webAudioUp()) { guardNotice("PTT: radio audio isn't connected"); return; }
  const char* m = curMode();
  static const char* NOT_VOICE[] = {"CW", "CWR", "FT8", "FT4", "FT2", "JTTY", "RTTY", "PSK31"};
  for (const char* v : NOT_VOICE)
    if (!strcasecmp(m, v)) { guardNotice("PTT: voice modes only"); return; }
  char why[48];
  if (!txAllowed(why, sizeof why)) { guardNotice(why); return; }
  webAudioPtt(true);
  pttHeld = true;
}
void pttRelease() { if (pttHeld) { webAudioPtt(false); pttHeld = false; } }

// ---- dimming: after S.dim minutes without a touch the backlight drops; a touch wakes it ----
void dimPollT5() {
  if (!S.dim || dimmedNow) return;
  if (millis() - lastTouchAt > DIM_MIN[S.dim] * 60000UL) { dimmedNow = true; M5.Display.setBrightness(8); }
}
bool touchWakes() {                     // true when this touch only woke the screen
  lastTouchAt = millis();
  if (!dimmedNow) return false;
  dimmedNow = false;
  M5.Display.setBrightness(brightLevel());
  return true;
}

// ---- the Power page ----
void drawPowerT5() {
  page = PG_POWER;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Power", nullptr);
  int lvl = M5.Power.getBatteryLevel();
  int mv = M5.Power.getBatteryVoltage();
  bool chg = M5.Power.isCharging();
  char b[64];
  if (lvl >= 0 && lvl <= 100) snprintf(b, sizeof b, "Battery %d%%%s", lvl, chg ? ", charging" : "");
  else snprintf(b, sizeof b, "No battery reading");
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(TEXT, BG);
  tft.drawString(b, W / 2, TITLE_H + 110);
  snprintf(b, sizeof b, "%.2f V", mv / 1000.0f);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextColor(DIM, BG);
  tft.drawString(b, W / 2, TITLE_H + 180);
  drawBot(0, 2, "Power off", RED);
  drawBot(1, 2, "Restart", ACCENT);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextColor(DIM, BG);
  tft.drawString("Power off works on battery; with USB plugged in the Tab5 stays on.", W / 2, BOT_Y - 30);
  tft.endWrite();
}
void onPowerPress(int x, int y) {
  if (hitBack(x, y)) { drawAll(); return; }
  if (inR(botBtn(0, 2), x, y)) { saveSettings(); splash("Powering off..."); delay(500); M5.Power.powerOff(); delay(1500); drawPowerT5(); }
  else if (inR(botBtn(1, 2), x, y)) { saveSettings(); delay(200); ESP.restart(); }
}

// ---- over-the-air update: download with progress, then restart ----
void otaProgress(int pct, const char* line) {
  const int x = 60, w = W - 120, y = H / 2;
  tft.fillRect(0, y - 70, W, 50, BG);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(TEXT, BG);
  tft.drawString(line, W / 2, y - 45);
  tft.drawRoundRect(x, y, w, 40, 10, ACCENT);
  if (pct > 0) tft.fillRoundRect(x + 4, y + 4, (w - 8) * pct / 100, 32, 8, ACCENT);
}
}  // namespace t5

void otaInstall() {
  using namespace t5;
  if (otaState != OTA_AVAIL) return;
  otaSetState(OTA_RUNNING, "installing");
  screen = SCR_OTA;
  tft.fillScreen(BG);
  drawTitle("Firmware update", nullptr);
  char t[80];
  snprintf(t, sizeof t, "v%s  ->  v%s     keep the Tab5 powered", FW_VERSION, otaRemote);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(DIM, BG);
  tft.drawString(t, W / 2, TITLE_H + 60);
  otaProgress(0, "downloading");
  tlsTryLock(15000);                            // let a spot request that's under way finish
  WiFiClientSecure c;
  c.setInsecure();
  c.setTimeout(20);
  httpUpdate.rebootOnUpdate(false);
  httpUpdate.onProgress([](int cur, int total) {
    static int last = -1;
    int pct = total > 0 ? (int)((int64_t)cur * 100 / total) : 0;
    if (pct != last) { last = pct; char b[24]; snprintf(b, sizeof b, "installing %d%%", pct); t5::otaProgress(pct, b); }
  });
  String url = String(OTA_BASE) + "jesdr-cyd-" + PIOENV + "-ota.bin";
  t_httpUpdate_return r = httpUpdate.update(c, url);
  if (r == HTTP_UPDATE_OK) { otaProgress(100, "done, restarting"); delay(1500); ESP.restart(); }
  snprintf(t, sizeof t, "failed: %s", httpUpdate.getLastErrorString().c_str());
  otaSetState(OTA_FAIL, t);
  otaProgress(0, t);
  delay(3000);
  tlsUnlock();
  screen = SCR_MAIN;
  drawSetup();
}
