// Over-the-air update: progress and install screens (part of the firmware build unit: included by main.cpp, in order)
#pragma once

void otaDrawProgress(int pct, const char* line) {
  int w = L.W - 40, x = 20, y = L.H / 2;
  tft.fillRect(x, y - 30, w, 22, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString(line, L.W / 2, y - 18, 2);
  tft.drawRoundRect(x, y, w, 18, 4, C_ACCENT);
  if (pct > 0) tft.fillRoundRect(x + 2, y + 2, (w - 4) * pct / 100, 14, 3, C_ACCENT);
}

// runs in loop(): blocks while downloading, then restarts on success
void otaInstall() {
  if (otaState != OTA_AVAIL) return;
  otaSetState(OTA_RUNNING, "installing");
  screen = SCR_OTA;
  tft.fillScreen(C_BG);
  drawTitleBar("Firmware update", nullptr, nullptr);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  char t[64];
  snprintf(t, sizeof t, "v%s  ->  v%s", FW_VERSION, otaRemote);
  tft.drawString(t, L.W / 2, TITLE_H + 24, 2);
  tft.drawString("Keep the display powered", L.W / 2, L.H - 30, 1);
  otaDrawProgress(0, "downloading");
  tlsTryLock(15000);                            // let a spot request that's under way finish
  updateMemory(true);                           // the main screen isn't showing: give its memory to TLS
  memReport("update install");
  WiFiClientSecure c;
  c.setInsecure();
  c.setTimeout(20);
  httpUpdate.rebootOnUpdate(false);
  httpUpdate.onProgress([](int cur, int total) {
    static int last = -1;
    int pct = total > 0 ? (int)((int64_t)cur * 100 / total) : 0;
    if (pct != last) { last = pct; char b[24]; snprintf(b, sizeof b, "installing %d%%", pct); otaDrawProgress(pct, b); }
  });
  String url = String(OTA_BASE) + "jesdr-cyd-" + PIOENV + "-ota.bin";
  t_httpUpdate_return r = httpUpdate.update(c, url);
  if (r == HTTP_UPDATE_OK) {
    otaDrawProgress(100, "done, restarting");
    delay(1500);
    ESP.restart();
  }
  snprintf(t, sizeof t, "failed: %s", httpUpdate.getLastErrorString().c_str());
  otaSetState(OTA_FAIL, t);
  otaDrawProgress(0, "update failed");
  tft.setTextColor(C_AMBER, C_BG);
  tft.drawString(fitText(t, L.W - 10, 1), L.W / 2, L.H / 2 + 34, 1);
  delay(3000);
  updateMemory(false);
  tlsUnlock();
  showSetup();
}
