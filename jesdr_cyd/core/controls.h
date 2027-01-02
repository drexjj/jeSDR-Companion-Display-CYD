// Operator controls: logic (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Operator controls: logic
// ============================================================================
bool isCwMode() { return !strncmp(curMode(), "CW", 2); }
bool isDigMode() { const char* m = curMode(); return !strncmp(m, "DIG", 3) || isJeOnlyMode(m); }
bool isFtxMode() { const char* m = curMode(); return !strcmp(m, "FT8") || !strcmp(m, "FT4") || !strcmp(m, "FT2"); }
#if defined(UI_TAB5)
int modeFamily() { return isCwMode() ? 1 : (isFtxMode() ? 3 : (isDigMode() ? 2 : 0)); }   // FTx: its own pages
const Page* curPages() { return isCwMode() ? PAGES_CW : (isFtxMode() ? PAGES_FTX : (isDigMode() ? PAGES_DIG : PAGES_STD)); }
int nPages() { return curPages() == PAGES_FTX ? 3 : NPAGES; }
#else
int modeFamily() { return isCwMode() ? 1 : (isDigMode() ? 2 : 0); }
const Page* curPages() { return isCwMode() ? PAGES_CW : (isDigMode() ? PAGES_DIG : PAGES_STD); }
int nPages() { return NPAGES; }
#endif
// the page showing (pageIdx is put back to 0 when the mode family changes; until then, stay inside)
const Page& curPage() { return curPages()[pageIdx % nPages()]; }
// the keyboard-to-keyboard digital modes (text panels on the Tab5)
bool isDigiTextMode() { const char* m = curMode(); return !strcmp(m, "RTTY") || !strcmp(m, "PSK") || !strcmp(m, "JTTY") || !strcmp(m, "JS8"); }
// The control in tile i of a page. The FT8 decodes tile is only there in FT8, FT4 and FT2: in
// the other data modes AGC takes its place on the RX page, elsewhere its tile is left empty.
// CESSB only in USB and LSB (the only modes jeSDR applies it to), no MACRO tile in RADE (FreeDV).
int pageCtl(const Page& pg, int i) {
  int id = pg.ids[i];
  const char* m = curMode();
  if (id == C_FT8 && !isFtxMode()) return &pg == &PAGES_DIG[0] ? C_AGC : -1;
  if (id == C_CESSB && strcmp(m, "USB") && strcmp(m, "LSB")) return -1;
  if (id == C_MACRO && !strcmp(m, "RADE")) return -1;
#ifdef UI_TAB5
  if (id == C_LOG) return C_COND;                 // the Tab5 has LOG in its bottom row instead
#endif
  if (id == C_MON && hpsdrMode()) return C_AB;    // HPSDR: VFO A/B where the TX monitor would be
  if ((id == C_CESSB || id == C_HEARD) && hpsdrMode()) return C_TUNE;   // and TUNE for jeSDR's own
  if (id == C_MACRO && hpsdrMode()) return C_REC;  // and the recorder for jeSDR's text macros
  return id;
}

int ft8Count = 0;                // decodes in the list (filled by the WSJT-X UDP listener)
bool ft8Unseen = false;          // new decodes since the list was last opened
bool scopeReset = false;
bool iqPaused = false;                    // true while an update needs the memory and bandwidth
void updateIqWanted() {
#if defined(UI_TAB5)
  if (isFtxMode()) { iqWanted = false; return; }  // FTx shows the slot map, not the waterfall: no IQ needed
#endif
  iqWanted = (S.wf || cwOn) && !iqPaused;
}
int cwWpm() { return (int)lroundf(1200.0f / (cwDitBlocks * CW_BLOCK_MS)); }

bool rigHas(const String& list, const char* name) {
  if (!capsKnown) return true;                    // unknown: offer it, errors are harmless
  String hay = " " + list + " ";
  return hay.indexOf(String(" ") + name + " ") >= 0;
}

// With radio audio on, the Tab5's VOL tile drives its own speaker (spkVol(), 0..100 %) instead of
// jeSDR's AF level; the tile reads SPKR then.
bool volIsSpeaker() {
#if defined(HAL_AUDIO_TAB5)
  return S.audio;
#else
  return false;
#endif
}
// The speaker has one volume for the voice and CW modes and one for the data modes, which
// are often much louder; switching mode switches between them. Percent, in 5 % steps.
uint8_t& spkVol() { return isDigMode() ? S.volDig : S.vol; }
void spkApply() {                               // a squared curve: fine control at the quiet end
  float p = spkVol() / 100.0f;
  spkGain = 4.0f * p * p;
}
uint32_t volSaveAt = 0;                         // speaker volume changed: save it shortly

void speakerVolSync() {                         // once a second, and at start-up
  spkApply();
  Ctl& c = CTL[C_VOL];
  bool sp = volIsSpeaker();
  const char* lbl = sp ? "SPKR" : "VOL";
  bool changed = strcmp(c.label, lbl) != 0;
  c.label = lbl;
  if (sp) {
    if (panelCtl != C_VOL || millis() - panelTouched > 1500) {
      float v = spkVol() / 100.0f;
      if (!c.known || c.value != v) { c.value = v; changed = true; }
      c.known = true;
      c.isFloat = true;
    }
  } else if (changed) {
    c.known = false;                            // back to the radio: read its AF level again
  }
  if (changed) { dCtl = true; if (panelCtl == C_VOL) dPanel = true; }
}

bool ctlSupported(int id) {
  const Ctl& c = CTL[id];
  if (hpsdrMode()) {                              // HPSDR: IF GAIN is the HL2's LNA gain; the rest is ours
    if (id == C_IFG || id == C_DRIVE || id == C_WPM) return true;
    if (id == C_SPLIT || id == C_RIT || id == C_XIT || id == C_AB) return true;   // ours: the radio's NCOs
    if (id == C_TUNE) return true;
#if defined(HAL_AUDIO_TAB5)
    if (id == C_COMP) return true;                // the speech processor (hp_mod.h)
    if (id == C_REC) return true;                 // the recorder (web_audio.h)
#endif
#if defined(HAL_AUDIO_TAB5)
    if (id == C_AGC || id == C_FILTER || id == C_MIC) return true;
    if (id == C_NR || id == C_NB || id == C_NOTCH || id == C_SQL) return true;   // the receiver's own (hp_demod.h)
    if (id == C_VOL) return volIsSpeaker();
#endif
    return false;
  }
  if (id == C_VOL && volIsSpeaker()) return true;
  // in jeSDR's own data modes the filter belongs to the decoder; a Hamlib "M USB <width>"
  // would also drop the radio out of FT8
  if (c.kind == K_FILTER && isJeOnlyMode(curMode())) return false;
  if (DEMO_MODE) return true;
  switch (c.kind) {
    case K_LEVEL: case K_AGC: case K_CYCLE: return rigHas(rigLevels, c.name);
    case K_CONSOLE: case K_CONFLAG: return consoleOk;
    case K_FUNC:                   return rigHas(rigFuncs, c.name);
    case K_TCIFUNC: case K_OFFSET: return tciUp;
    default:                       return true;
  }
}

const char* agcName(int v) {
  switch (v) {
    case 0: return "OFF"; case 1: return "SFAST"; case 2: return "FAST"; case 3: return "SLOW";
    case 4: return "USER"; case 5: return "MED"; case 6: return "AUTO";
  }
  return "--";
}

String bwText(int pb) {
  char b[12];
  if (pb >= 1000) snprintf(b, sizeof b, "%.1fk", pb / 1000.0f);
  else snprintf(b, sizeof b, "%d", pb);
  return String(b);
}

String ctlValue(int id, bool longForm) {
  const Ctl& c = CTL[id];
  if (!ctlSupported(id)) return "n/a";
  switch (c.kind) {
    case K_LEVEL: case K_CONSOLE:
      if (!c.known) return "--";
      if (c.isFloat) return String((int)lroundf(c.value * 100)) + "%";
      return String((int)lroundf(c.value)) + (longForm ? c.unit : "");
    case K_FUNC: case K_TCIFUNC: case K_SPLIT: case K_CONFLAG:
      if (!c.known) return "--";
      return c.on ? "ON" : "OFF";
    case K_CYCLE:
      if (!c.known) return "--";
      return c.value < 0.5f ? String("OFF") : String((int)lroundf(c.value));
    case K_AGC:
      return c.known ? agcName((int)c.value) : "--";
    case K_FILTER:
      if (hpsdrMode() && pbShift) {               // "2.4k +0.3": dragged off where the mode puts it
        char b[24];
        snprintf(b, sizeof b, "%s %+.1f", bwText(rig.passband).c_str(), pbShift / 1000.0f);
        return String(b);
      }
      return bwText(rig.passband);
    case K_LOCAL:
      if (!cwOn) return "OFF";
      return cwLocked ? String(cwWpm()) + (longForm ? " wpm" : "w") : String("ON");
    case K_ACTION:
      if (id == C_MACRO) return macroSetName(false);
      if (id == C_ZERO) {
        double hz = zeroBeatHz();
        if (!cwOn) return "OFF";
        if (!hz) return "--";
        char b[16];
        snprintf(b, sizeof b, "%+d", (int)lround(hz - (double)rig.freq));
        return String(b);
      }
      if (id == C_HEARD) return heardN ? String(heardN) : String("MAP");
      if (id == C_MEM) return "LIST";
      if (id == C_SPOTS) return String(spotCount());
      if (id == C_LOG) return "+QSO";
      if (id == C_COND) { int f = sfiNow(); return f >= 0 ? String("SFI ") + f : String("VIEW"); }
      if (id == C_TUNE) return hp::tuneOn ? String("ON AIR") : String(S.tunePwrHp) + "%";
      if (id == C_REC) { static const char* const R[6] = {"OPEN", "REC", "REC MSG", "PLAY", "PLAY", "SENDING"}; return R[recState() % 6]; }
      if (id == C_AB) {                           // VFO B, kHz
        if (!splitTxHz) return "A=B";
        char b[16];
        snprintf(b, sizeof b, "%.1f", splitTxHz / 1000.0);
        return String(b);
      }
      return ft8Count ? String(ft8Count) : String("--");
    case K_OFFSET: {
      if (!c.on && !longForm) return "OFF";
      char b[16];
      snprintf(b, sizeof b, "%+d%s", c.offset, longForm ? " Hz" : "");
      return String(b);
    }
  }
  return "";
}

bool ctlActive(int id) {
  const Ctl& c = CTL[id];
  if (c.kind == K_LOCAL)  return cwOn;
  if (c.kind == K_ACTION) return (id == C_FT8 && ft8Unseen) || (id == C_ZERO && cwOn && cwLocked) || (id == C_TUNE && hp::tuneOn) || (id == C_REC && recState());
  return (c.kind == K_FUNC || c.kind == K_TCIFUNC || c.kind == K_SPLIT || c.kind == K_OFFSET ||
          c.kind == K_CYCLE || c.kind == K_CONFLAG) && c.known && c.on;
}

void ctlSendLevel(int id) {
  if (hpsdrMode() && id != C_VOL) {               // the HL2's LNA: 0..100 here = -12..+48 dB
    const Ctl& h = CTL[id];
    if (id == C_IFG) hp::setLna((int)lroundf(h.value * 60 / 100));
    else if (id == C_DRIVE) {
      S.driveHp = constrain((int)lroundf(h.value * 100), 0, 100);
      hp::setDrive(S.driveHp);
      int b = bandIndex(rig.freq);
      if (b >= 0 && b < 9) S.driveBand[b] = S.driveHp;   // each band keeps its own
      volSaveAt = millis();
    }
    else if (id == C_MIC)   { S.micHp = constrain((int)lroundf(h.value * 100), 0, 100); volSaveAt = millis(); }
    else if (id == C_WPM)   { S.wpmHp = constrain((int)lroundf(h.value), 5, 50); hp::wpm = S.wpmHp; volSaveAt = millis(); }
    else if (id == C_SQL)   { S.sqlHp = constrain((int)lroundf(h.value * 100), 0, 100); volSaveAt = millis(); }
    return;
  }
  Ctl& c = CTL[id];
  if (id == C_VOL && volIsSpeaker()) {            // the Tab5's speaker, not the radio
    spkVol() = constrain((int)lroundf(c.value * 20) * 5, 0, 100);
    c.value = spkVol() / 100.0f;
    spkApply();
    volSaveAt = millis();
    return;
  }
  if (c.kind == K_CONSOLE) {                      // coalesced: the console task sends the latest value
    conIfPending = (int)lroundf(c.value);
    conIfAt = millis();
    return;
  }
  char cmd[48];
  if (c.isFloat) snprintf(cmd, sizeof cmd, "L %s %.2f", c.name, c.value);
  else snprintf(cmd, sizeof cmd, "L %s %d", c.name, (int)lroundf(c.value));
  rigSet(cmd);
}

void ctlSendOffset(int id) {
  Ctl& c = CTL[id];
  if (hpsdrMode()) { applyHpFreqs(); dScope = true; return; }   // RIT in the receiver, XIT on the TX NCO
  char cmd[48];
  snprintf(cmd, sizeof cmd, "%s_offset:0,%d;", c.name, c.offset);
  tciQueue(cmd);
  snprintf(cmd, sizeof cmd, "%s_enable:0,%s;", c.name, c.on ? "true" : "false");
  tciQueue(cmd);
}

void levelRange(const Ctl& c, float& mn, float& mx, float& step) {
  if (&c == &CTL[C_VOL] && volIsSpeaker()) { mn = 0; mx = 1; step = 0.05f; return; }   // 5 % steps
  if (c.isFloat) { mn = 0; mx = 1; step = 0.05f; }
  else { mn = c.minV; mx = c.maxV; step = c.stepV; }
}

void ctlStep(int id, int dir) {
  Ctl& c = CTL[id];
  if (c.kind == K_LEVEL || c.kind == K_CONSOLE) {
    float mn, mx, step;
    levelRange(c, mn, mx, step);
    c.value = constrain(c.value + dir * step, mn, mx);
    c.known = true;
    ctlSendLevel(id);
  } else if (c.kind == K_OFFSET) {
    c.offset = constrain(c.offset + dir * (int)c.stepV, (int)c.minV, (int)c.maxV);
    c.on = c.known = true;
    ctlSendOffset(id);
  }
  dCtl = dSub = dPanel = true;
}

void ctlSetFraction(int id, float t) {
  Ctl& c = CTL[id];
  t = constrain(t, 0.0f, 1.0f);
  if (c.kind == K_LEVEL || c.kind == K_CONSOLE) {
    float mn, mx, step;
    levelRange(c, mn, mx, step);
    if (c.isFloat) step = 0.01f;
    c.value = constrain(roundf((mn + t * (mx - mn)) / step) * step, mn, mx);
    c.known = true;
    ctlSendLevel(id);
  } else if (c.kind == K_OFFSET) {
    c.offset = (int)(c.minV + t * (c.maxV - c.minV)) / 10 * 10;
    c.on = c.known = true;
    ctlSendOffset(id);
  }
  dCtl = dSub = dPanel = true;
}

// ---- HPSDR: the filter's shift and per-mode memories, the manual notch, RIT / XIT, split, VFO B ----
int pbShift = 0;
uint32_t notchRf[4] = {0, 0, 0, 0};
int hpFam() {                                     // the filter memory for the mode: SSB, CW, AM, FM, DIGI
  if (isCwMode()) return 1;
  if (!strcmp(rig.mode, "AM")) return 2;
  if (!strcmp(rig.mode, "FM")) return 3;
  if (!strncmp(rig.mode, "DIG", 3) || !strncmp(rig.mode, "PKT", 3)) return 4;
  return 0;
}
int ritNow() { return hpsdrMode() && CTL[C_RIT].on ? CTL[C_RIT].offset : 0; }
int xitNow() { return hpsdrMode() && CTL[C_XIT].on ? CTL[C_XIT].offset : 0; }
void hpFilterRecall() { int f = hpFam(); rig.passband = S.pbW[f]; pbShift = S.pbS[f]; }
void hpFilterSave() { int f = hpFam(); S.pbW[f] = rig.passband; S.pbS[f] = pbShift; volSaveAt = millis(); }
// the radio's receive and transmit NCOs: RX on the dial (RIT is done in the receiver), TX on VFO B
// in split, plus XIT
void applyHpFreqs() {
  if (!hpsdrMode() || !rig.freq) return;
  static int lastBand = -2;                       // DRIVE per band: a new band brings its own
  int b = bandIndex(rig.freq);
  if (b != lastBand) {
    lastBand = b;
    if (b >= 0 && b < 9 && S.driveBand[b] <= 100 && S.driveBand[b] != S.driveHp) {
      S.driveHp = S.driveBand[b];
      CTL[C_DRIVE].value = S.driveHp / 100.0f;
      hp::setDrive(S.driveHp);
      dCtl = true;
    }
  }
  uint32_t tx = (CTL[C_SPLIT].on && splitTxHz) ? splitTxHz : rig.freq;
  hp::tuneRx(rig.freq);
  hp::tuneTx((uint32_t)((int64_t)tx + xitNow()));
}
// new filter edges, Hz from the dial (without RIT): a width, and a shift from where the mode puts it
void hpSetEdges(int lo, int hi) {
  if (hi < lo) { int t = lo; lo = hi; hi = t; }
  int fam = hpFam(), maxW = fam == 3 ? 15000 : (fam == 2 ? 7000 : 3600);
  int w = constrain(hi - lo, 50, maxW);
  rig.passband = w;
  int bl, bh;
  passbandHz(bl, bh);                             // where the mode puts that width
  pbShift = constrain(lo - bl, -3500, 3500);
  hpFilterSave();
  dSub = dCtl = dScope = true;
}
// VFO A/B: swap them (B empty: B = A first)
void abSwap() {
  if (!hpsdrMode() || !rig.freq || locked) return;
  if (!splitTxHz) splitTxHz = rig.freq;
  else { uint32_t a = rig.freq; setFreq(splitTxHz); splitTxHz = a; }
  splitFromSpot = false;
  applyHpFreqs();
  dHeader = dSub = dCtl = dScope = true;
}

void filterPresets(const int*& p, int& n) {
  static const int SSB[] = {1800, 2100, 2400, 2700, 3000};
  static const int CWP[] = {250, 500, 800, 1200, 2400};
  static const int AMP[] = {4000, 6000, 9000};
  static const int FMP[] = {10000, 15000};
  if (isCwMode())                   { p = CWP; n = 5; }
  else if (!strcmp(rig.mode, "AM")) { p = AMP; n = 3; }
  else if (!strcmp(rig.mode, "FM")) { p = FMP; n = 2; }
  else                              { p = SSB; n = 5; }
}

void openPanel(int id) {
  panelCtl = id;
  panelTouched = millis();
  dCtl = dPanel = true;
}

void closePanel() {
  if (panelCtl < 0) return;
  panelCtl = -1;
  dCtl = true;
  scopeRepaint = true;
}


// read one control back from rigctld; marks the UI dirty only if something changed
void ctlRead(int id) {
  if (hpsdrMode()) return;                        // nothing to ask: the settings are ours
  Ctl& c = CTL[id];
  String r[2];
  char cmd[40];
  float oldV = c.value; bool oldOn = c.on, oldKnown = c.known;
  switch (c.kind) {
    case K_LEVEL: case K_AGC:
      snprintf(cmd, sizeof cmd, "l %s", c.name);
      if (rigQuery(cmd, r, 1) != RIG_OK) return;
      if (c.kind == K_LEVEL) c.isFloat = r[0].indexOf(".") >= 0;
      c.value = r[0].toFloat();
      break;
    case K_FUNC:
      snprintf(cmd, sizeof cmd, "u %s", c.name);
      if (rigQuery(cmd, r, 1) != RIG_OK) return;
      c.on = r[0].toInt() != 0;
      break;
    case K_CYCLE:                                 // "0.50": half of the way to max
      snprintf(cmd, sizeof cmd, "l %s", c.name);
      if (rigQuery(cmd, r, 1) != RIG_OK) return;
      c.value = lroundf(r[0].toFloat() * c.maxV);
      c.on = c.value > 0;
      break;
    case K_SPLIT:
      if (rigQuery("s", r, 2) != RIG_OK) return;
      c.on = r[0].toInt() != 0;
      break;
    default:
      return;
  }
  c.known = true;
  if (c.value != oldV || c.on != oldOn || !oldKnown) {
    dCtl = dSub = true;
    if (panelCtl == id) dPanel = true;
  }
}

void discoverCaps() {
  // Right after jeSDR (re)starts, its rigctld can answer before it knows its levels: an error or
  // an empty list. Ask again every 5 s until both lists come back, so the tiles don't stay n/a.
  static uint32_t lastTry = 0;
  if (lastTry && millis() - lastTry < 5000) return;
  lastTry = millis();
  String r[1];
  // jeSDR's rigctld lists them under the get commands ("l ?", "u ?"); Hamlib's own rigctld takes
  // the capital forms, so those are the fallback
  RigResult a = rigQuery("l ?", r, 1);
  if (a == RIG_ERR) a = rigQuery("L ?", r, 1);
  if (a == RIG_OK) rigLevels = r[0];
  RigResult b = rigQuery("u ?", r, 1);
  if (b == RIG_ERR) b = rigQuery("U ?", r, 1);
  if (b == RIG_OK) rigFuncs = r[0];
  if (a == RIG_TIMEOUT || b == RIG_TIMEOUT) return;          // try again
  capsKnown = (a == RIG_OK && b == RIG_OK);
  rigLevels.trim();
  rigFuncs.trim();
  if (!capsKnown || !rigLevels.length() || !rigFuncs.length()) {
    Serial.println("rigctld: no level or function list yet, asking again");
    dCtl = true;
    return;
  }
  lastTry = 0;
  capsPending = false;
  Serial.printf("rigctld levels: %s\nrigctld funcs: %s\n", rigLevels.c_str(), rigFuncs.c_str());
  dCtl = true;
}

// round-robin: the visible page plus the controls shown as status badges
void pollNextCtl() {
  static uint8_t rr = 0;
  int list[8], n = 0;
  const Page& pg = curPage();
  for (int i = 0; i < 4; i++) if (pageCtl(pg, i) >= 0) list[n++] = pageCtl(pg, i);
  const int extra[] = {C_NR, C_NB, C_AGC, C_SPLIT};
  for (int e : extra) {
    bool dup = false;
    for (int k = 0; k < n; k++) if (list[k] == e) dup = true;
    if (!dup) list[n++] = e;
  }
  for (int tries = 0; tries < n; tries++) {
    int id = list[rr++ % n];
    CtlKind k = CTL[id].kind;
    if (k != K_LEVEL && k != K_FUNC && k != K_AGC && k != K_SPLIT && k != K_CYCLE) continue;
    if (!ctlSupported(id)) continue;
    if (id == C_VOL && volIsSpeaker()) continue;   // the speaker is ours, nothing to read
    if (id == panelCtl && millis() - panelTouched < 1500) continue;   // don't fight the user
    ctlRead(id);
    return;
  }
}

void demoControls() {
  for (int i = 0; i < C_COUNT; i++) CTL[i].known = true;
  CTL[C_VOL].value = 0.6f;  CTL[C_IFG].value = 60;  CTL[C_AGC].value = 5;
  CTL[C_SQL].value = 0.0f;  CTL[C_DRIVE].value = 0.8f; CTL[C_MIC].value = 0.5f;
  CTL[C_WPM].value = 20;    CTL[C_NR].value = 5; CTL[C_NR].on = true;
  CTL[C_CESSB].on = true;
}

// A tap on a control that switches or steps something in the radio (everything but the
// adjustable levels and the controls that open a screen). Shared by every screen version.
// FT8 / FT4 / FT2: the settings that get in the way. jeSDR itself already bypasses NR, the auto
// notch, the RX equalizer, the TX compressor and equalizer and CESSB in these modes, and its
// squelch works in FM only. What still matters: the noise blanker (it works on the raw IQ, before
// the decoder sees it) and RIT, XIT and split (they move the receive or transmit frequency away
// from the dial and the slot you picked). Going into FTx they're turned off, and NR too (so the
// tile says so); NR and NB come back as they were when you leave FTx.
void ftxPrepare(bool entering) {
  static bool saved = false, nbWas = false;
  static float nrWas = 0;
  Ctl &nr = CTL[C_NR], &nb = CTL[C_NB];
  char cmd[48];
  if (entering) {
    saved = true;
    nrWas = nr.known ? nr.value : 0;
    nbWas = nb.known && nb.on;
    nr.value = 0; nr.on = false; nr.known = true;
    rigSet("L NR 0.00");
    nb.on = false; nb.known = true;
    rigSet("U NB 0");
    if (tciUp) {
      tciQueue("rit_enable:0,false;");
      tciQueue("xit_enable:0,false;");
    }
    CTL[C_RIT].on = CTL[C_XIT].on = false;
    if (CTL[C_SPLIT].on || splitTxHz) {
      rigSet("S 0 VFOA");
      CTL[C_SPLIT].on = false; splitTxHz = 0; splitFromSpot = false;
    }
    Serial.println("[ftx] NR off, NB off, RIT / XIT off, split off");
  } else if (saved) {
    saved = false;
    if (nrWas > 0) {
      nr.value = nrWas; nr.on = true;
      snprintf(cmd, sizeof cmd, "L NR %.2f", nrWas / nr.maxV);
      rigSet(cmd);
    }
    if (nbWas) { nb.on = true; rigSet("U NB 1"); }
    Serial.printf("[ftx] back: NR %d, NB %s\n", (int)lroundf(nrWas), nbWas ? "on" : "off");
  }
  dCtl = dSub = true;
}

void ctlToggle(int id) {
  if (id < 0 || !ctlSupported(id)) return;
  Ctl& c = CTL[id];
  char cmd[48];
  switch (c.kind) {
    case K_FUNC:
      c.on = !c.on; c.known = true;
      if (hpsdrMode()) { if (id == C_NB) { S.nbHp = c.on; volSaveAt = millis(); } break; }   // the receiver's own
      snprintf(cmd, sizeof cmd, "U %s %d", c.name, c.on ? 1 : 0);
      rigSet(cmd);
      break;
    case K_TCIFUNC:
      c.on = !c.on; c.known = true;
      if (hpsdrMode()) { if (id == C_NOTCH) { S.anfHp = c.on; volSaveAt = millis(); } break; }   // auto-notch
      snprintf(cmd, sizeof cmd, "%s:0,%s;", c.name, c.on ? "true" : "false");
      tciQueue(cmd);
      break;
    case K_AGC: {
      const int seq[] = {2, 5, 3, 0};             // FAST, MED, SLOW, OFF
      int i = 0;
      while (i < 4 && seq[i] != (int)c.value) i++;
      c.value = seq[(i + 1) % 4];
      c.known = true;
      if (hpsdrMode()) { S.agcHp = (uint8_t)c.value; saveSettings(); dCtl = true; break; }   // our own AGC (hp_demod.h)
      snprintf(cmd, sizeof cmd, "L AGC %d", (int)c.value);
      rigSet(cmd);
      break;
    }
    case K_FILTER: {
      const int* p; int n;
      filterPresets(p, n);
      int i = 0;
      while (i < n && p[i] <= rig.passband) i++;
      rig.passband = p[i % n];
      if (hpsdrMode()) { pbShift = 0; hpFilterSave(); dSub = dCtl = dScope = true; break; }   // our own filter (hp_demod.h)
      snprintf(cmd, sizeof cmd, "M %s %d", rig.mode, rig.passband);
      rigSet(cmd);
      break;
    }
    case K_SPLIT:
      c.on = !c.on; c.known = true;
      if (hpsdrMode()) {                          // TX on VFO B (B empty: B = A)
        if (c.on && !splitTxHz) splitTxHz = rig.freq;
        splitFromSpot = false;
        applyHpFreqs();
        dSub = dScope = true;
        break;
      }
      rigSet(c.on ? "S 1 VFOB" : "S 0 VFOA");
      if (!c.on) { splitTxHz = 0; splitFromSpot = false; }
      break;
    case K_CYCLE:                                   // NR: 0 (OFF), 1 ... 10, then OFF again
      c.value = c.value >= c.maxV - 0.5f ? 0 : lroundf(c.value) + 1;
      c.on = c.value > 0; c.known = true;
      if (hpsdrMode()) {                          // NR 0..10, COMP 0..10: ours
        if (id == C_NR) { S.nrHp = (uint8_t)c.value; volSaveAt = millis(); }
        if (id == C_COMP) { S.compHp = (uint8_t)c.value; volSaveAt = millis(); }
        break;
      }
      snprintf(cmd, sizeof cmd, "L %s %.2f", c.name, c.value / c.maxV);
      rigSet(cmd);
      break;
    case K_CONFLAG:                                 // CESSB on / off, by the jeSDR console
      c.on = !c.on; c.known = true;
      conFlagAt = millis();
      snprintf(cmd, sizeof cmd, "%s %s", c.name, c.on ? "ON" : "OFF");
      consoleQueue(cmd);
      break;
    case K_LOCAL:                                   // CW decoder on / off
      cwOn = !cwOn;
      updateIqWanted();
      scopeReset = true;
      break;
    default:
      return;
  }
  dCtl = dSub = true;
}
