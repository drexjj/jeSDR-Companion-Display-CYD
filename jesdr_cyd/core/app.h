// The core's start-up and its share of the main loop: settings, the radio links, the network,
// the web page and updates. A screen (ui/app.h, or the Tab5's own) runs its part beside it.
// (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// first thing at power-up; returns the maintenance step to run (boards without PSRAM), or 0
uint32_t coreBegin() {
  Serial.begin(SERIAL_BAUD);
  {
    static const char* RR[] = {"unknown", "power on", "external pin", "software restart", "crash (panic)",
                               "interrupt watchdog", "task watchdog", "other watchdog", "deep sleep",
                               "brownout (power supply dipped)", "SDIO"};
    int r = (int)esp_reset_reason();
    Serial.printf("\njeSDR companion v%s %s, built " __DATE__ " " __TIME__ ", last restart: %s\n", FW_VERSION, PIOENV,
                  r >= 0 && r < (int)(sizeof RR / sizeof RR[0]) ? RR[r] : "?");
  }
  loadSettings();
  loadMems();
  maintTakeResult();
  uint32_t maint = otaLowMem() && (maintMagic == MAINT_CHECK || maintMagic == MAINT_INSTALL) ? maintMagic : 0;
  if (!maint) maintMagic = 0;
  initMacroDefaults();
  for (int i = 0; i < NBANDS; i++) bandMem[i] = BANDS[i].def;
  for (int i = 0; i < C_COUNT; i++) CTL[i].isFloat = CTL[i].maxV <= 1.0f;
  if (DEMO_MODE) { demoControls(); strcpy(myCall, "N0CALL"); strcpy(myGrid, "EM15"); demoSpots(); demoHeard(); demoSolar(); supplyV = 13.8f; supplyA = 2.1f; supplyOk = true; }
  for (int i = 0; i < FFT_N; i++) win[i] = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * i / (FFT_N - 1)));
  return maint;
}

// Wi-Fi and the tasks for the radio links (TCI, console, spots); waits up to 8 s for Wi-Fi
void coreStartNetwork() {
  if (DEMO_MODE) return;
  if (!myCall[0] && S.call.length()) strlcpy(myCall, S.call.c_str(), sizeof myCall);   // until jeSDR says otherwise
  if (!myGrid[0] && S.grid.length()) strlcpy(myGrid, S.grid.c_str(), sizeof myGrid);
  Serial.printf("[boot] starting Wi-Fi (%s)\n", wifiConfigured() ? "set up" : "not set up yet");
  startNetwork();
  Serial.println("[boot] Wi-Fi started");
  if (hpsdrMode()) {                                // an HPSDR radio, directly: none of jeSDR's links
    Serial.println("[boot] radio: HPSDR P1, directly (no jeSDR)");
    hp::begin();
    catEnable(S.catHp);                             // SETUP > CAT server
  } else {
    xTaskCreatePinnedToCore(tciTask, "tci", 6144, nullptr, 1, &tciTaskH, 0);
    xTaskCreatePinnedToCore(consoleTask, "console", 5120, nullptr, 1, &conTaskH, 0);   // 4096 left under 700 bytes spare
    logBegin();                                     // jeSDR's logbook (connects only when used)
  }
  xTaskCreatePinnedToCore(spotTask, "spots", lowMem() ? 7168 : 12288, nullptr, 1, &spotTaskH, 0);
  uint32_t t1 = millis();
  while (wifiConfigured() && WiFi.status() != WL_CONNECTED && millis() - t1 < 8000) delay(100);
}

void coreLoop() {
  static bool wasCw = false;                      // leaving CW: the CW decoder goes off
  bool cw = isCwMode();
  if (wasCw && !cw && cwOn) { cwOn = false; updateIqWanted(); scopeReset = true; dCtl = true; }
  wasCw = cw;
  static bool wasFtx = false;                     // into or out of FT8 / FT4 / FT2 (core/controls.h)
  if (!DEMO_MODE && rig.online && isFtxMode() != wasFtx) { wasFtx = isFtxMode(); ftxPrepare(wasFtx); }
  static uint32_t memAt = 0;
  if (millis() - memAt > 60000) { memAt = millis(); memReport("running"); }
  pollSerialCmd();
  pollWeb();
  catPoll();                                      // (HPSDR) what a CAT program asked for
#if !defined(UI_TAB5)
  if (volSaveAt && millis() - volSaveAt > 2000) { volSaveAt = 0; saveSettings(); }   // (the Tab5's screen loop does this)
#endif
  if (radioRestartAt && millis() > radioRestartAt) { saveSettings(); Serial.println("[boot] radio changed: restarting"); delay(100); ESP.restart(); }

  // every screen: TX, SWR and the guards must be seen wherever the operator is
  if (uiRigPollAllowed()) pollRig();
  swrGuardPoll();
  if (otaCheckReq && otaLowMem()) otaCheckLowMem();
  if (otaInstallReq) {
    otaInstallReq = false;
    if (otaLowMem() && otaState == OTA_AVAIL) maintRestart(MAINT_INSTALL, "Restarting to install the update");
    else otaInstall();
  }

  // decoders
  if (DEMO_MODE) demoDecodes(); else pollUdp();

  {                                             // IQ stream health, every 10 s while it runs
    static uint32_t at = 0, lastN = 0;
    if (millis() - at >= 10000) {
      uint32_t n = iqSamples, secs = at ? (millis() - at) / 1000 : 0;
      if (secs && n != lastN) {
        String extra;
#if HPSDR_OK
        if (hpsdrMode()) {
          char t[120];
          snprintf(t, sizeof t, ", %lu packets lost; radio task %lu%% of core 0, receiver %lu%% of core 1; HL2 %.0f C",
                   (unsigned long)hp::lost, (unsigned long)(hp::busyUs / (secs * 10000)),
                   (unsigned long)(hp::hpRxBusyUs / (secs * 10000)), hp::tempC());
          extra = t;
          hp::busyUs = 0; hp::hpRxBusyUs = 0;
        }
#endif
        Serial.printf("[iq] %lu samples/s (the radio sends %lu), socket backlog up to %d KB%s\n",
                      (unsigned long)((n - lastN) / secs), (unsigned long)iqRate, tciBacklogMax / 1024, extra.c_str());
      }
      at = millis(); lastN = n; tciBacklogMax = 0;
    }
  }

  static uint32_t lastSec = 0;
  if (millis() - lastSec > 1000) {
    lastSec = millis();
    if (!DEMO_MODE && !ntpStarted && WiFi.status() == WL_CONNECTED) { configTzTime(LOCAL_TZ, NTP_SERVER); ntpStarted = true; }
    wifiWatchdog();
  }
}
