// CW zero-beat and TX guard (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// CW zero-beat: tune the dial onto the signal the CW decoder is following
// ============================================================================
double zeroBeatHz() {
  float tone = cwToneHz;
  if (!cwOn || isnan(tone) || !rig.freq) return 0;
  double center = ddsHz > 0 ? (double)ddsHz : (double)rig.freq;
  return center + (S.inv ? -tone : tone);
}

void zeroBeat() {
  if (locked) return;
  if (!cwOn) {                                // first tap turns the decoder on
    cwOn = true;
    updateIqWanted();
    scopeReset = true;
    return;
  }
  double hz = zeroBeatHz();
  if (hz > 0) setFreq((uint32_t)(hz / 10 + 0.5) * 10);
}

// ============================================================================
// TX guard: SWR limit while transmitting, band check before a macro transmits
// ============================================================================
char guardMsg[40] = "";
uint32_t guardAt = 0;                         // declared early (drawSub shows the notice)

void guardNotice(const char* t) {
  strncpy(guardMsg, t, sizeof guardMsg - 1);
  guardMsg[sizeof guardMsg - 1] = 0;
  guardAt = millis();
  dSub = true;
}

// true if a transmission on the dial, in the current mode, stays inside the band plan
bool txInBand(char* why, int cap) {
  if (!S.bandGuard || !rig.freq) return true;
  int reg = S.bandPlan >= 2 ? S.bandPlan - 1 : regionFromGrid(myGrid);
  const BpSeg* t = reg == 1 ? BP_R1 : (reg == 2 ? BP_R2 : BP_R3);
  int lo = 0, hi = 0;
  if (!isCwMode()) passbandHz(lo, hi);       // the signal's width around the dial
  double f = (CTL[C_SPLIT].on && splitTxHz) ? splitTxHz : rig.freq;   // where we'd transmit
  if (bandPlanKind(t, f + lo) && bandPlanKind(t, f) && bandPlanKind(t, f + hi)) return true;
  snprintf(why, cap, "%.3f MHz: outside the band (Region %d)", f / 1e6, reg);
  return false;
}

// called before any transmitting macro or ANSWER; false (with a reason) to refuse
bool txAllowed(char* why, int cap) {
  if (hpsdrMode() && !hp::streaming) { snprintf(why, cap, "the %s isn't connected", hp::boardName); return false; }
  if (!txInBand(why, cap)) return false;
  return true;
}

void swrGuardPoll() {
  static uint32_t overSince = 0;
  static bool tripped = false;
  if (guardAt && millis() - guardAt > 8000) { guardAt = 0; dSub = true; }
  if (!rig.ptt) { overSince = 0; tripped = false; return; }
  float lim = SWR_LIMIT[S.swrMax];
  if (!lim || tripped || rig.swr <= 0) return;
  if (rig.swr <= lim) { overSince = 0; return; }
  if (!overSince) { overSince = millis(); return; }
  if (millis() - overSince < 300) return;     // two readings over the limit
  tripped = true;
  if (hpsdrMode()) hp::txAbort("TX stopped: SWR over the SETUP limit");
  macroStop();                                // stop whatever was sending
  webAudioPtt(false);
  if (!DEMO_MODE) rigSet("T 0");              // and drop PTT
  char t[40];
  snprintf(t, sizeof t, "SWR %.1f: TX STOPPED", rig.swr);
  guardNotice(t);
  setMacroStatus(t);
}
