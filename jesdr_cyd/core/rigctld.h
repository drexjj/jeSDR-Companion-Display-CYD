// Hamlib rigctld client (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Hamlib rigctld client (runs on the main loop, core 1)
// ============================================================================
WiFiClient rc;
int rigTimeouts = 0;
uint32_t lastGoodReply = 0;
uint32_t rigLastTry = 0;
bool strengthUnsupported = false, powerUnsupported = false, swrUnsupported = false;
uint8_t strengthErrs = 0, powerErrs = 0, swrErrs = 0;   // error replies in a row; 3 = unsupported

void setOnline(bool on) {
  if (rig.online != on) {
    rig.online = on;
    dSub = dScope = dMeter = true;
    updateLed();
  }
}

bool rigConnect() {
  if (hpsdrMode()) return false;                  // an HPSDR radio has no rigctld
  if (rc.connected()) return true;
  if (millis() - rigLastTry < 3000) return false;
  rigLastTry = millis();
  rc.stop();
  if (!rc.connect(S.host.c_str(), RIG_PORT, 1500)) return false;
  rc.setTimeout(300);
  rc.setNoDelay(true);
  rigTimeouts = 0;
  capsPending = true;
  // ask again for readings an earlier connection refused (jeSDR may have been starting up)
  strengthUnsupported = powerUnsupported = swrUnsupported = false;
  strengthErrs = powerErrs = swrErrs = 0;
  return true;
}

void rigDrop() {
  rc.stop();
  setOnline(false);
}

// Send one rigctld command as a single packet. A send that fails (the socket's buffers full,
// as happens when the network is short of memory) counts as a timeout right away instead of
// waiting 300 ms for a reply that can't come.
bool rigSend(const char* cmd) {
  char b[64];
  int n = snprintf(b, sizeof b, "%s\n", cmd);
  if (n <= 0 || n >= (int)sizeof b) return false;
  if (rc.write((const uint8_t*)b, n) == (size_t)n) return true;
  if (++rigTimeouts >= 3) rigDrop();
  return false;
}

RigResult rigQuery(const char* cmd, String out[], int n) {
  if (!rigConnect()) return RIG_TIMEOUT;
  while (rc.available()) rc.read();
  if (!rigSend(cmd)) return RIG_TIMEOUT;
  for (int i = 0; i < n; i++) {
    String s = rc.readStringUntil('\n');
    if (s.length() == 0) {
      if (++rigTimeouts >= 3) rigDrop();
      return RIG_TIMEOUT;
    }
    s.trim();
    if (s.startsWith("RPRT")) {          // error reply, e.g. "RPRT -11"
      rigTimeouts = 0;
      lastGoodReply = millis();
      return RIG_ERR;
    }
    out[i] = s;
  }
  rigTimeouts = 0;
  lastGoodReply = millis();
  setOnline(true);
  return RIG_OK;
}

bool rigSet(const char* cmd) {
  if (DEMO_MODE) return true;
  if (!rigConnect()) return false;
  while (rc.available()) rc.read();
  if (!rigSend(cmd)) return false;
  String s = rc.readStringUntil('\n');
  s.trim();
  if (s.length() == 0) { if (++rigTimeouts >= 3) rigDrop(); return false; }
  lastGoodReply = millis();
  return s == "RPRT 0";
}

void setFreq(uint32_t f) {
  if (f < 100000 || f > 60000000) return;
  rig.freq = f;
  localTuneAt = millis();
  int b = bandIndex(f);
  if (b >= 0) bandMem[b] = f;
  if (hpsdrMode()) { hp::tune(f); dHeader = dScope = true; return; }   // straight to the radio's NCO
  char cmd[24];
  snprintf(cmd, sizeof cmd, "F %lu", (unsigned long)f);
  rigSet(cmd);
  dHeader = dScope = true;
}

void consoleQueue(const char* s);

// The mode the operator just picked. jeSDR can switch RADE straight back to USB when a TCI
// client is connected (its TCI side calls RADE "usb"), so the console task sends it again.
char modeWant[10] = "";
uint32_t modeWantAt = 0;
uint8_t modeRetries = 0;

void setMode(const char* m) {
  if (hpsdrMode()) {                              // the display demodulates (web_audio.h): the mode is ours
    if (isJeOnlyMode(m)) return;                  // FT8, RTTY, RADE... are jeSDR's own
    strncpy(rig.mode, m, sizeof rig.mode - 1);
    jmode[0] = 0;
    rig.passband = !strncmp(m, "CW", 2) ? 500 : !strcmp(m, "AM") ? 6000 : !strcmp(m, "FM") ? 10000 : 2700;
    dHeader = dSub = dCtl = dScope = true;
    return;
  }
  if (DEMO_MODE || consoleOk) {                   // jeSDR console: every mode, FT8 included
    strncpy(modeWant, m, sizeof modeWant - 1);
    modeWantAt = millis();
    modeRetries = 0;
    strncpy(jmode, m, sizeof jmode - 1);          // optimistic; the next "?MODE" confirms
    char cmd[24];
    snprintf(cmd, sizeof cmd, "mode %s", m);
    consoleQueue(cmd);
  } else if (!isJeOnlyMode(m)) {                  // console unreachable: Hamlib can do the basic modes
    const char* h = !strcmp(m, "DIGI") ? "PKTUSB" : m;
    strncpy(rig.mode, h, sizeof rig.mode - 1);
    char cmd[24];
    snprintf(cmd, sizeof cmd, "M %s 0", h);
    rigSet(cmd);
  }
  dHeader = dSub = dCtl = true;
}

void pushSample(int db, bool tx) {
  hist[histHead] = (int8_t)constrain(db, DB_MIN, DB_MAX);
  histTx[histHead] = tx;
  histHead = (histHead + 1) % HIST;
  dScope = true;
}

void simulateMeter() {
  static float level = -40;
  static uint32_t burstUntil = 0;
  if (millis() > burstUntil && random(100) < 3) burstUntil = millis() + random(800, 4000);
  float target = (millis() < burstUntil) ? random(-6, 30) : random(-48, -36);
  level += (target - level) * 0.35f;
  rig.strength = (int)level;
  rig.strengthOk = true;
  pushSample(rig.strength, false);
  setOnline(true);
  dMeter = true;
}

void pollRig() {
  static uint32_t last = 0;
  static uint8_t phase = 0;
  if (millis() - last < POLL_MS) return;
  last = millis();

  if (DEMO_MODE) { simulateMeter(); return; }
  if (hpsdrMode()) return;                        // the HPSDR task keeps rig.online (core/hpsdr.h)
  if (WiFi.status() != WL_CONNECTED) { setOnline(false); return; }
  if (!rc.connected()) {
    setOnline(false);
    if (!rigConnect()) return;
  }

  String r[2];
  switch (phase++ % 4) {
    case 0:
      if (rigQuery("f", r, 1) == RIG_OK) {
        uint32_t f = (uint32_t)strtod(r[0].c_str(), nullptr);
        if (f && f != rig.freq && millis() - localTuneAt > 800) {   // a reply from before our tune is stale
          rig.freq = f;
          int b = bandIndex(f);
          if (b >= 0) bandMem[b] = f;
          dHeader = dScope = true;
        }
      }
      break;
    case 1:
      if (rigQuery("m", r, 2) == RIG_OK) {
        if (strcmp(rig.mode, r[0].c_str())) { strncpy(rig.mode, r[0].c_str(), sizeof rig.mode - 1); dHeader = true; }
        int pb = r[1].toInt();
        if (pb != rig.passband) { rig.passband = pb; dSub = dCtl = true; }
      }
      break;
    case 2:
      if (rigQuery("t", r, 1) == RIG_OK) {
        bool p = r[0].toInt() != 0;
        if (p != rig.ptt) { rig.ptt = p; dMeter = dHeader = true; updateLed(); }
      }
      break;
    default:
      if (capsPending) discoverCaps();
      else pollNextCtl();
      break;
  }

  if (!rig.ptt) {
    if (!strengthUnsupported) {
      RigResult res = rigQuery("l STRENGTH", r, 1);
      if (res == RIG_OK) {
        strengthErrs = 0;
        rig.strength = r[0].toInt();
        rig.strengthOk = true;
        pushSample(rig.strength, false);
        dMeter = true;
      } else if (res == RIG_ERR && ++strengthErrs >= 3) {
        strengthUnsupported = true;
        rig.strengthOk = false;
        dMeter = true;
      }
    }
  } else {
    if (!powerUnsupported) {
      RigResult res = rigQuery("l RFPOWER_METER_WATTS", r, 1);
      if (res == RIG_OK) { powerErrs = 0; rig.watts = r[0].toFloat(); }
      else if (res == RIG_ERR && ++powerErrs >= 3) { powerUnsupported = true; rig.watts = -1; }
    }
    if (!swrUnsupported) {
      RigResult res = rigQuery("l SWR", r, 1);
      if (res == RIG_OK) { swrErrs = 0; rig.swr = r[0].toFloat(); }
      else if (res == RIG_ERR && ++swrErrs >= 3) { swrUnsupported = true; rig.swr = -1; }
    }
    pushSample(DB_MAX, true);
    dMeter = true;
  }

  if (millis() - lastGoodReply > 3000) setOnline(false);
}
