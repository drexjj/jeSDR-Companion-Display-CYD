// Touch handling (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Touch
// ============================================================================
int touchRawX = 0, touchRawY = 0;        // last raw reading, for the serial log
bool readTouch(int& x, int& y) {
  int rx, ry;
  if (!halTouchRaw(rx, ry)) return false;
  touchRawX = rx; touchRawY = ry;
#if TOUCH_DEBUG
  Serial.printf("raw x=%d y=%d\n", rx, ry);
#endif
  // raw -> landscape (rotation 1) coordinates first
  int lx, ly;
  if (S.calValid) {                                 // on-screen calibration
    lx = (int)lroundf(S.cal[0] * rx + S.cal[1] * ry + S.cal[2]);
    ly = (int)lroundf(S.cal[3] * rx + S.cal[4] * ry + S.cal[5]);
  } else {                                          // board defaults (display_hal.h)
    halTouchGuess(rx, ry, lx, ly);
  }
  lx = constrain(lx, 0, HAL_LW - 1);
  ly = constrain(ly, 0, HAL_LH - 1);
  // then turned to match the display rotation
  switch (S.rot) {
    case 0:  x = HAL_LH - 1 - ly; y = lx;              break;
    case 2:  x = ly;              y = HAL_LW - 1 - lx; break;
    case 3:  x = HAL_LW - 1 - lx; y = HAL_LH - 1 - ly; break;
    default: x = lx;              y = ly;              break;
  }
  return true;
}

Target hitPanel(int x, int y) {
  if (inRect(x, y, panelClose())) return T_P_CLOSE;
  Rect b = panelBar();
  Rect bb = {b.x, (int16_t)(b.y - 6), b.w, (int16_t)(b.h + 12)};
  if (inRect(x, y, bb)) return T_P_BAR;
  for (int i = 0; i < panelBtnCount(panelCtl); i++)
    if (inRect(x, y, panelBtn(panelCtl, i))) return (Target)(T_P_DN + i);
  return T_P_NONE;
}

Target hitMain(int x, int y) {
  if (L.ptt.w && inRect(x, y, L.ptt)) return T_PTT;
  if (battRect.w && inRect(x, y, battRect)) return T_BATT;
  if (L.clock.w ? inRect(x, y, L.clock) : (y >= L.subY && y < L.subY + L.subH && x >= L.W - 92)) return T_CLOCK;
  if (inRect(x, y, L.band)) return T_BAND;
  if (inRect(x, y, L.mode)) return T_MODE;
  if (inRect(x, y, L.freq)) return T_FREQ;
  if (y >= L.scoY && y < L.scoY + L.scoH) return panelCtl >= 0 ? hitPanel(x, y) : T_SCOPE;
  int i = constrain((x - 2) / (L.tileW + 2), 0, 4);
  if (y >= L.ctlY && y < L.ctlY + L.ctlH) { hitIdx = i; return i < 4 ? T_CTL : T_PAGE; }
  if (y >= L.tileY) {
    const Target t[] = {T_TUNE_DN, T_FREQKEY, T_TUNE_UP, T_LOCK, T_SETUP};
    return t[i];
  }
  return T_NONE;
}

void tune(int dir) {
  if (locked) return;
  int64_t f = rig.freq;
  int64_t base = (f / tuneStep) * tuneStep;
  if (f != base) f = dir > 0 ? base + tuneStep : base;
  else f += (int64_t)dir * tuneStep;
  setFreq((uint32_t)f);
}







void onPanelPress(Target t, int x) {
  if (panelCtl < 0) return;
  panelTouched = millis();
  Ctl& c = CTL[panelCtl];
  switch (t) {
    case T_P_CLOSE: closePanel(); return;
    case T_P_BAR: { Rect b = panelBar(); ctlSetFraction(panelCtl, (float)(x - b.x) / b.w); break; }
    case T_P_DN: ctlStep(panelCtl, -1); break;
    case T_P_UP: ctlStep(panelCtl, +1); break;
    case T_P_TOGGLE: c.on = !c.on; c.known = true; ctlSendOffset(panelCtl); dCtl = dSub = true; break;
    case T_P_CLR: c.offset = 0; c.known = true; ctlSendOffset(panelCtl); dCtl = dSub = true; break;
    default: break;
  }
  dPanel = true;
}

void onMainPress(Target t, int x, int y) {
  switch (t) {
    case T_CLOCK: showCond(); break;
    case T_BATT:  showPower(); break;
    case T_PTT:   pttDown(); break;
    case T_BAND: if (!locked) showBandSheet(); break;
    case T_MODE: if (!locked) showModeSheet(); break;
    case T_FREQ: {
      int rx = x - L.freq.x;
      for (int i = 0; i < nDigits; i++)
        if (rx >= digits[i].x0 - 2 && rx <= digits[i].x1 + 2) {
          tuneStep = digits[i].place;
          dHeader = dTiles = dSub = true;               // the STEP badge too
          break;
        }
      break;
    }
    case T_SCOPE:
      if (wfMode() && !locked) {                    // tap to tune
        if (y - L.scoY < L.specH && spotTap(x, y - L.scoY)) break;   // on a spot: its exact frequency
        if (cwOn && y - L.scoY >= L.scoH - CW_STRIP_H) { zeroBeat(); break; }   // CW text strip: zero-beat
        float off = (x - L.W / 2) * (float)SPANS[S.spanIdx] / L.W;
        uint32_t f = (uint32_t)((int64_t)rig.freq + (int64_t)off);
        setFreq((f + 5) / 10 * 10);
      }
      break;
    case T_CTL:     ctlTap(pageCtl(curPages()[pageIdx], hitIdx)); break;
    case T_PAGE:    closePanel(); pageIdx = (pageIdx + 1) % NPAGES; dCtl = true; break;
    case T_TUNE_DN: tune(-1); break;
    case T_TUNE_UP: tune(+1); break;
    case T_FREQKEY: if (!locked) showFreqEntry(); break;
    case T_LOCK:    locked = !locked; dHeader = dSub = dTiles = true; break;
    case T_SETUP:   panelCtl = -1; showSetup(); break;
    case T_P_DN: case T_P_UP: case T_P_TOGGLE: case T_P_CLR: case T_P_BAR: case T_P_CLOSE:
      onPanelPress(t, x);
      break;
    default: break;
  }
  (void)y;
}

void onSetupPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) {                                   // Done
      saveSettings();
      if (netDirty) { startNetwork(); netDirty = false; }
      setupPage = 0;
      showMain();
    } else if (x > L.W - 72) {                      // More / Back
      setupPage = (setupPage + 1) % SETUP_PAGES;
      showSetup();
    }
    return;
  }
  int pos = setupFirst() + (y - TITLE_H) / setupRowH();
  if (pos >= setupLast()) return;
  int r = SETUP_ORDER[pos];
  switch (r) {
    case R_SSID: showWifi(); break;
    case R_PASS: showKeyboard(KT_PASS, "Wi-Fi password for " + S.ssid, S.pass); break;
    case R_HOST: showKeyboard(KT_HOST, "IP address of the radio running jeSDR", S.host); break;
    case R_MYCALL: showKeyboard(KT_MYCALL, "Your call sign (jeSDR's MYCALL)", myCall); break;
    case R_MYGRID: showKeyboard(KT_MYGRID, "Your grid square, e.g. EN52 or EN52wa", myGrid); break;
    case R_ROT: {
      int k = 0;
      while (k < 4 && ROT_ORDER[k] != S.rot) k++;
      S.rot = ROT_ORDER[(k + 1) % 4];
      saveSettings();
      applyRotation();
      showSetup();
      break;
    }
    case R_CAL: startCalibration(); break;
    case R_INV:
    case R_SWAP:
      if (r == R_INV) S.invert = !S.invert;
      else S.swapRB = !S.swapRB;
      halSetPanelOpts(S.invert, S.swapRB);
      saveSettings();
      showSetup();
      break;
    case R_WF:    S.wf = !S.wf; updateIqWanted(); dScope = true; drawSetupRow(R_WF); break;
    case R_SPAN:  S.spanIdx = (S.spanIdx + 1) % NSPANS; wfStatsInit = false; drawSetupRow(R_SPAN); break;
    case R_IQINV: S.inv = !S.inv; drawSetupRow(R_IQINV); break;
    case R_PEAK:  S.peakIdx = (S.peakIdx + 1) % 5; drawSetupRow(R_PEAK); break;
    case R_WFBLK: S.wfBlk = (S.wfBlk + 1) % 6; drawSetupRow(R_WFBLK); break;
    case R_WFCON: S.wfCon = (S.wfCon + 1) % 4; drawSetupRow(R_WFCON); break;
    case R_BPLAN: S.bandPlan = (S.bandPlan + 1) % 5; drawSetupRow(R_BPLAN); break;
    case R_UNITS: S.miles = !S.miles; drawSetupRow(R_UNITS); break;
    case R_POTA:  S.pota = !S.pota; spotRestart = true; drawSetupRow(R_POTA); break;
    case R_SWRMAX: S.swrMax = (S.swrMax + 1) % 4; drawSetupRow(R_SWRMAX); break;
    case R_BGUARD: S.bandGuard = !S.bandGuard; drawSetupRow(R_BGUARD); break;
    case R_BRIGHT:
      S.bright = (S.bright + 1) % 4;
      halSetBrightness(brightLevel());
      drawSetupRow(R_BRIGHT);
      break;
    case R_DIM: S.dim = (S.dim + 1) % 6; wakeScreen(); drawSetupRow(R_DIM); break;
    case R_NIGHT:
      S.night = !S.night;
      applyTheme(S.night);
      saveSettings();
      showSetup();
      break;
    case R_KNOB:
      if (S.knA < 0 || S.knB < 0) break;           // pins first, on the web page
      S.knob = !S.knob;
      knobBegin();
      drawSetupRow(R_KNOB);
      break;
    case R_AUDIO:
      S.audio = !S.audio;
      if (S.audio) webAudioBegin();
      saveSettings();
      applyRotation();                              // the PTT button comes or goes
      showSetup();
      break;
    case R_VOL: S.vol = S.vol >= 100 ? 0 : (S.vol + 10) / 10 * 10; drawSetupRow(R_VOL); break;
    case R_SOLAR: S.solar = !S.solar; if (S.solar) solarWant = true; dSub = true; drawSetupRow(R_SOLAR); break;
    case R_FW:
      if (!otaSupported() || otaState == OTA_CHECKING || otaState == OTA_RUNNING) break;
      if (otaState == OTA_AVAIL) {
        if (otaArmedAt && millis() - otaArmedAt < 5000) { otaArmedAt = 0; otaInstallReq = true; }
        else otaArmedAt = millis();
      } else if (WiFi.status() == WL_CONNECTED) otaCheckReq = true;
      drawSetupRow(R_FW);
      break;
    case R_CLUSTER:
      S.cluster = (S.cluster + 1) % 5;
      if (S.cluster == 4 && !S.clusterHost.length()) S.cluster = 0;    // Custom needs a host (web page)
      spotRestart = true;
      drawSetupRow(R_CLUSTER);
      break;
    case R_RESET:
      if (resetArmedAt && millis() - resetArmedAt < 4000) resetAllSettings();
      resetArmedAt = millis();
      drawSetupRow(R_RESET);
      break;
  }
}

void onWifiPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) showSetup();
    else if (x > L.W - 72) scanWifi();
    return;
  }
  int i = (y - TITLE_H) / wifiRowH();
  int shown = min(netCount, wifiRows() - 1);
  if (i < shown) {
    if (netOpen[i]) {
      S.ssid = netSsid[i];
      S.pass = "";
      saveSettings();
      startNetwork();
      showSetup();
    } else {
      pendingSsid = netSsid[i];
      showKeyboard(KT_PASS, "Password for " + pendingSsid, pendingSsid == S.ssid ? S.pass : String(""));
    }
  } else if (i == shown) {
    showKeyboard(KT_SSID, "Network name (SSID)", "");
  }
}

void onKeyPress(int x, int y) {
  if (y < KB_TOP) return;
  int rh = kbRowH(), kw = kbKeyW();
  int r = (y - KB_TOP) / rh;
  if (r < 4) {
    int c = min(x / kw, 9);
    if (kbText.length() < 63) kbText += KB_ROWS[kbLayer][r][c];
    drawKbField();
    return;
  }
  int xx = 0;
  for (int k = 0; k < 6; k++) {
    int w = (k == 5) ? L.W - xx : (int)(KB_SPECIAL_U[k] * kw);
    if (x >= xx && x < xx + w) {
      switch (k) {
        case 0: kbLayer = kbLayer == 1 ? 0 : 1; drawKeyboard(); break;
        case 1: kbLayer = kbLayer == 2 ? 0 : 2; drawKeyboard(); break;
        case 2: if (kbText.length() < 63) kbText += ' '; drawKbField(); break;
        case 3: if (kbText.length()) kbText.remove(kbText.length() - 1); drawKbField(); break;
        case 4: keyboardDone(false); break;
        case 5: keyboardDone(true); break;
      }
      return;
    }
    xx += w;
  }
}

void handleTouch() {
  static bool active = false;
  static Target tgt = T_NONE;
  static uint32_t pressedAt = 0, lastRepeat = 0, lastSeen = 0;
  int x, y;
  bool down = readTouch(x, y);
  uint32_t now = millis();

  if (down) {
    lastSeen = now;
    lastActivity = now;
    static int touchLogs = 0;                        // the first presses go to the serial log
    if (!active && touchLogs < 12) { touchLogs++; Serial.printf("[touch] press at %d,%d raw %d,%d (screen %d)\n", x, y, touchRawX, touchRawY, (int)screen); }
    if (!active && dimmed) {                         // the first touch only wakes the screen
      wakeScreen();
      active = true;
      tgt = T_NONE;
      return;
    }
    if (!active) {
      active = true;
      pressedAt = lastRepeat = now;
      tgt = T_NONE;
      switch (screen) {
        case SCR_MAIN:  tgt = hitMain(x, y); onMainPress(tgt, x, y); break;
        case SCR_SETUP: onSetupPress(x, y); break;
        case SCR_WIFI:  onWifiPress(x, y); break;
        case SCR_KEYS:  onKeyPress(x, y); break;
        case SCR_BAND: case SCR_MODE: onSheetPress(x, y); break;
        case SCR_FREQ:  onFreqPress(x, y); break;
        case SCR_CAL:   onCalPress(x, y); break;
        case SCR_DECODES: onDecodesPress(x, y); break;
        case SCR_MACROS:  onMacrosPress(x, y); break;
        case SCR_HEARD:   onHeardPress(x, y); break;
        case SCR_MEM:     onMemPress(x, y); break;
        case SCR_SPOTS:   onSpotListPress(x, y); break;
        case SCR_COND:    onCondPress(x, y); break;
        case SCR_POWER:   onPowerPress(x, y); break;
        case SCR_LOG:     onLogFormPress(x, y); break;
        case SCR_LOGL:    onLogListPress(x, y); break;
      }
      return;
    }
    if (screen == SCR_CAL && calStep >= 4 && y > TITLE_H) {
      tft.fillCircle(x, y, 2, C_ACCENT);              // touch test: draw while dragging
    } else if (screen == SCR_MAIN) {
      bool rep = now - pressedAt > 450 && now - lastRepeat > 90;
      if (rep && (tgt == T_TUNE_DN || tgt == T_TUNE_UP)) {            // hold to keep tuning
        lastRepeat = now;
        tune(tgt == T_TUNE_DN ? -1 : +1);
      } else if (rep && (tgt == T_P_DN || tgt == T_P_UP)) {           // hold - / +
        lastRepeat = now;
        onPanelPress(tgt, x);
      } else if (tgt == T_P_BAR && now - lastRepeat > 80) {           // drag along the bar
        lastRepeat = now;
        onPanelPress(T_P_BAR, x);
      }
    }
  } else if (active && now - lastSeen > 60) {        // debounce the resistive panel
    if (tgt == T_PTT) pttUp();                        // letting go of PTT un-keys
    active = false;
    tgt = T_NONE;
  }
}
