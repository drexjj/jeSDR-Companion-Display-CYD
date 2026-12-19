// The screen's start-up and its share of the main loop, for the boards that use this screen
// code (every board but the Tab5). (part of the firmware build unit: included by main.cpp)
#pragma once

void splash(const char* line) {
  tft.fillScreen(C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_ACCENT, C_BG);
  tft.setFreeFont(&FreeSansBold18pt7b);
  tft.drawString("jeSDR", L.W / 2, L.H / 2 - 24);
  tft.setTextFont(1);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("companion display", L.W / 2, L.H / 2 + 4, 2);
  tft.drawString(String(BOARD_NAME) + "  v" + FW_VERSION, L.W / 2, L.H / 2 + 20, 1);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString(line, L.W / 2, L.H / 2 + 40, 2);
}

// may the core poll rigctld now? Not while calibrating touch or showing an update.
bool uiRigPollAllowed() { return screen != SCR_CAL && screen != SCR_OTA; }

void uiSetup(uint32_t maint) {
  halLedBegin();
  setLed(false, false, true);
  applyTheme(S.night);

  halBegin();                                       // panel, backlight and touch (display_hal.h)
  halSetBrightness(brightLevel());
  if (!maint) knobBegin();
  if (!maint && !DEMO_MODE && S.audio) webAudioBegin();
  if (maint) {                                      // update mode: no screen buffers, no radio link
    halSetRotation(S.rot);
    computeLayout(S.rot);
    halSetPanelOpts(S.invert, S.swapRB);
    runMaintenance(maint);
  }
  applyRotation();
  halSetPanelOpts(S.invert, S.swapRB);
  for (int i = 0; i < HIST; i++) { hist[i] = DB_MIN; histTx[i] = false; }
  speakerVolSync();

  // escape hatch during the splash:
  //   tap         -> landscape + open SETUP
  //   hold 3 s    -> touch calibration
  Serial.printf("[boot] screen %dx%d, splash shown\n", (int)tft.width(), (int)tft.height());
  splash("tap: reset rotation   hold: calibrate");
  bool rescue = false, calibrate = false;
  uint32_t t0 = millis();
  int trx, try_;
  while (millis() - t0 < 1800) { if (halTouchRaw(trx, try_)) { rescue = true; break; } delay(20); }
  if (rescue) {
    S.rot = 1;
    saveSettings();
    applyRotation();
    uint32_t held = millis();
    while (halTouchRaw(trx, try_)) {
      if (!calibrate && millis() - held > 3000) { calibrate = true; splash("release to start calibration"); }
      delay(20);
    }
    delay(150);
  }

  if (!DEMO_MODE) {
    splash(wifiConfigured() ? ("Connecting to " + S.ssid).c_str() : "Wi-Fi not set up");
    coreStartNetwork();
  }

  // boards without a tested touch default ask for the four taps once
  if (TOUCH_CAL_REQUIRED && !S.calValid) calibrate = true;

  Serial.printf("[boot] opening %s\n", calibrate ? "touch calibration" : (maintShowSetup || rescue || (!DEMO_MODE && !wifiConfigured())) ? "SETUP" : "the main screen");
  if (calibrate) startCalibration();
  else if (maintShowSetup) { setupPage = setupPos(R_FW) / SETUP_PER_PAGE; showSetup(); }
  else if (rescue || (!DEMO_MODE && !wifiConfigured())) showSetup();
  else showMain();
}

#if HAL_KIND == HAL_TAB5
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
  showMain();
}
#else
void checkRadioUpdate() {}
#endif

void uiLoop() {
  spriteLoanPoll();
  handleTouch();
  checkRadioUpdate();

  if (screen == SCR_HEARD && heardDirty) drawHeard();
  if (screen == SCR_SPOTS && spotGen != splGen && millis() - splDrawn > 2000) drawSpotList();
  if (screen == SCR_COND && (solarDirty || millis() - condDrawn > 60000)) drawCond();   // the grayline moves
  if (solarDirty && screen != SCR_COND) { solarDirty = false; if (screen == SCR_MAIN) dSub = true; }
  dimPoll();
  knobPoll();
  if (supplyDirty) { supplyDirty = false; if (screen == SCR_MAIN) dSub = true; }
  if (webAudioPoll()) { if (screen == SCR_MAIN) dHeader = dSub = true; if (screen == SCR_SETUP) drawSetupRow(R_AUDIO); }
  if (relayoutDirty) { relayoutDirty = false; applyRotation(); }
  if (themeDirty) { themeDirty = false; applyTheme(S.night); redrawCurrentScreen(); }
  if (otaDirty) { otaDirty = false; dSub = true; if (screen == SCR_SETUP) drawSetupRow(R_FW); }

  // waterfall lines
  if (DEMO_MODE) {
    static uint32_t lastDemo = 0;
    if (S.wf && millis() - lastDemo >= WF_LINE_MS) { lastDemo = millis(); demoRow(); }
    demoCw();
  } else if (fftPending) {
    fftToRow();
  }

  bool wm = wfMode();
  if (screen == SCR_MAIN && wm != lastWfMode) { dScope = true; dSub = true; }
  if (wm && S.wf) wfRetune();                   // slide the waterfall the moment the dial moves

  if (panelCtl >= 0 && millis() - panelTouched > 8000) closePanel();
  static int lastFam = -1;
  if (modeFamily() != lastFam) { lastFam = modeFamily(); pageIdx = 0; closePanel(); dCtl = true; }

  static uint32_t lastDecDraw = 0;
  if (screen == SCR_DECODES && ft8Dirty && millis() - lastDecDraw > 300) {
    lastDecDraw = millis();
    drawDecodes();
    ft8Dirty = false;
  }
  static uint32_t lastCwCount = 0;
  if (cwOn && cwOutCount != lastCwCount && screen == SCR_MAIN && panelCtl < 0) {
    lastCwCount = cwOutCount;
    if (!wfMode()) dScope = true;               // the waterfall redraws the strip by itself
  }
  static bool lastTci = false;
  if (tciUp != lastTci) { lastTci = tciUp; dCtl = true; }
  if (jmodeChanged) {
    jmodeChanged = false;
    dHeader = dSub = dCtl = true;
    if (screen == SCR_DECODES) ft8Dirty = true;
    if (screen == SCR_MACROS) macroDirty = true;
  }
  if (screen == SCR_MACROS) {
    if (macroDirty) drawMacros();
    else if (rig.ptt != lastMacroPtt) { lastMacroPtt = rig.ptt; drawMacroTitle(); }
  }
  if (ctlTciDirty) { ctlTciDirty = false; dCtl = dSub = true; if (panelCtl >= 0) dPanel = true; }

  static uint32_t lastSec = 0;
  if (millis() - lastSec > 1000) {
    lastSec = millis();
    if (screen == SCR_MAIN) {
      // the status line redraws when something in it changes; here only the clock's minute
      // and the Wi-Fi state, which nothing else reports
      static int lastMin = -1;
      static bool lastWifi = false;
      time_t now = time(nullptr);
      int mn = now > 1700000000 ? (int)(now / 60) : -1;
      bool wifi = WiFi.status() == WL_CONNECTED;
      if (mn != lastMin || wifi != lastWifi) { lastMin = mn; lastWifi = wifi; dSub = true; }
      if (cwOn) dCtl = true;
    }
    if (screen == SCR_SETUP) { drawSetupStatus(); if (resetArmedAt && millis() - resetArmedAt > 4000) { resetArmedAt = 0; drawSetupRow(R_RESET); } }
    battPoll();
    speakerVolSync();
    if (volSaveAt && millis() - volSaveAt > 2000) { volSaveAt = 0; saveSettings(); }
    if (battDirty) { battDirty = false; if (screen == SCR_MAIN) dSub = true; else if (screen == SCR_POWER) drawPower(); }
    updateLed();
  }

  if (screen == SCR_MAIN) {
    redrawMain();
    lastWfMode = wm;
  }
#if HAL_KIND == HAL_TAB5
  delay(2);          // the loop used to spin flat out; a short rest cuts the heat (a warm panel
                     // drifts the touch controller's reference) without slowing anything visible
#endif
}
