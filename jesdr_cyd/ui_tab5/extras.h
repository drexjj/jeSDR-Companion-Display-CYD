#include <Update.h>
#include <HTTPClient.h>
// M5Stack Tab5 screen: push to talk over jeSDR's web audio, the Power page (battery, power off,
// restart), screen dimming, and over-the-air updates with progress.
// (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
// ---- push to talk: hold the PTT button in the top bar (voice modes, guards apply) ----
bool pttHeld = false;
void pttPress() {
  if (hpsdrMode() && isCwMode()) {                // HPSDR, CW: KEY (hold for a carrier: tuning)
    char why[48];
    if (!txAllowed(why, sizeof why)) { guardNotice(why); return; }
    hp::keyManual(true);
    pttHeld = true;
    return;
  }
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
void pttRelease() { if (pttHeld) { webAudioPtt(false); if (hpsdrMode()) hp::keyManual(false); pttHeld = false; } }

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

namespace t5 { int otaLastPct = -1; }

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
  otaProgress(0, "pausing the waterfall and audio");
  tlsTryLock(15000);                            // let a spot request that's under way finish
  // The Tab5's Wi-Fi goes through the ESP32-C6 link, which the IQ stream and the audio stream
  // can fill on their own: stop both so the download has the link to itself
  audioHold = true;
  iqPaused = true;
  updateIqWanted();
  for (int i = 0; i < 30 && webAudioUp(); i++) delay(50);
  delay(600);                                   // let the IQ stream wind down
  // The file is downloaded into PSRAM first and written to flash only once it's all here. Writing
  // flash while the download runs stalls the Tab5's link to its Wi-Fi chip (the ESP32-C6), which
  // can drop the connection for good (the download stops, then nothing connects any more).
  // The download resumes where it stopped (an HTTP Range request), up to 8 times.
  WiFi.setSleep(false);
  String url = String(OTA_BASE) + "jesdr-cyd-" + PIOENV + "-ota.bin";
  uint8_t* img = nullptr;
  size_t total = 0, done = 0;
  bool ok = false;
  int fails = 0;
  snprintf(t, sizeof t, "failed");
  otaLastPct = -1;
  otaProgress(0, "downloading");
  while (fails <= 8) {
    if (WiFi.status() != WL_CONNECTED) {
      otaProgress(otaLastPct > 0 ? otaLastPct : 0, "Wi-Fi dropped: waiting for it");
      Serial.println("[ota] waiting for Wi-Fi");
      uint32_t w0 = millis();
      while (WiFi.status() != WL_CONNECTED && millis() - w0 < 30000) {
        if (millis() - w0 > 8000 && millis() - w0 < 8100) WiFi.reconnect();
        delay(100);
      }
      if (WiFi.status() != WL_CONNECTED) { fails++; snprintf(t, sizeof t, "failed: no Wi-Fi"); continue; }
      delay(1000);                                // let the link settle
    }
    WiFiClientSecure c;
    c.setInsecure();
    c.setTimeout(15000);                          // milliseconds
    HTTPClient h;
    h.setTimeout(15000);
    h.setReuse(false);
    if (!h.begin(c, url)) { fails++; snprintf(t, sizeof t, "failed: can't reach the update site"); delay(2000); continue; }
    if (done) h.addHeader("Range", "bytes=" + String((unsigned long)done) + "-");
    int code = h.GET();
    if (code != 200 && code != 206) {
      snprintf(t, sizeof t, "failed: HTTP %d %s", code, code < 0 ? h.errorToString(code).c_str() : "");
      Serial.printf("[ota] %s at %u of %u bytes\n", t, (unsigned)done, (unsigned)total);
      h.end(); fails++; delay(3000); continue;
    }
    if (done && code == 200) {                    // the server sent the whole file again: start over
      Serial.println("[ota] the server ignored the resume: starting over");
      done = 0;
    }
    if (!img) {
      int len = h.getSize();
      if (len <= 0) { snprintf(t, sizeof t, "failed: unknown file size"); h.end(); break; }
      total = (size_t)len;
      img = (uint8_t*)heap_caps_malloc(total, MALLOC_CAP_SPIRAM);
      if (!img) { snprintf(t, sizeof t, "failed: no room for the %u bytes", (unsigned)total); h.end(); break; }
    }
    WiFiClient* st = h.getStreamPtr();
    uint32_t lastData = millis();
    while (done < total && (h.connected() || st->available())) {
      size_t av = st->available();
      if (!av) { if (millis() - lastData > 15000) break; delay(2); continue; }
      size_t want = min(av, total - done);
      if (want > 8192) want = 8192;
      int n = st->readBytes(img + done, want);
      if (n <= 0) continue;
      done += n;
      lastData = millis();
      int pct = (int)((uint64_t)done * 90 / total);  // the download is 0..90 %, writing 90..100 %
      if (pct != otaLastPct) { otaLastPct = pct; char b2[32]; snprintf(b2, sizeof b2, "downloading %d%%", (int)((uint64_t)done * 100 / total)); otaProgress(pct, b2); }
    }
    h.end();
    if (done >= total) { ok = true; break; }
    fails++;
    Serial.printf("[ota] the download stopped at %u of %u bytes: resuming (%d)\n", (unsigned)done, (unsigned)total, fails);
    otaProgress(otaLastPct, "connection dropped: resuming");
    delay(3000);
  }
  if (ok) {                                       // all here: now write it to flash
    Serial.printf("[ota] downloaded %u bytes: writing\n", (unsigned)total);
    ok = false;
    if (!Update.begin(total)) snprintf(t, sizeof t, "failed: %s", Update.errorString());
    else {
      size_t w = 0;
      while (w < total) {
        size_t n = min((size_t)4096, total - w);
        if (Update.write(img + w, n) != n) break;
        w += n;
        int pct = 90 + (int)((uint64_t)w * 10 / total);
        if (pct != otaLastPct) { otaLastPct = pct; otaProgress(pct, "writing, don't switch off"); }
      }
      if (w < total) { snprintf(t, sizeof t, "failed: %s", Update.errorString()); Update.abort(); }
      else if (Update.end(true)) { free(img); otaProgress(100, "done, restarting"); delay(1500); ESP.restart(); }
      else snprintf(t, sizeof t, "failed: %s", Update.errorString());
    }
  } else if (fails > 8 && WiFi.status() == WL_CONNECTED)
    strlcat(t, " (restart the Tab5 and try again)", sizeof t);
  free(img);
  Serial.printf("[ota] %s\n", t);
  otaSetState(OTA_FAIL, t);
  otaProgress(0, t);
  delay(3000);
  iqPaused = false;
  updateIqWanted();
  audioHold = false;
  tlsUnlock();
  screen = SCR_MAIN;
  drawSetup();
}
