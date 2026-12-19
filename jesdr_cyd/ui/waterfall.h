// Waterfall rendering (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Waterfall rendering (UI side, core 1)
// ============================================================================
float rowDb[HAL_MAXW];
float spec[HAL_MAXW];
float pkDb[HAL_MAXW];            // spectrum peak hold
uint32_t pkMs[HAL_MAXW];
float noiseFloor = -100;
bool wfStatsInit = false;
bool lastWfMode = false;

bool wfMode() {
  if (!S.wf) return false;
  if (DEMO_MODE) return true;
  return iqLastMs && millis() - iqLastMs < 3000;
}


const int CW_STRIP_H = 12;
int cwStripH() { return cwOn ? CW_STRIP_H : 0; }

// decoded CW text along the bottom of the scope area
void drawCwStrip() {
  if (!cwOn) return;
  int h = CW_STRIP_H, y = L.scoH - h;
  sprScope.fillRect(0, y, L.W, h, C_PANEL);
  sprScope.drawFastHLine(0, y, L.W, C_EDGE);
  char lbl[16];
  bool lock = cwLocked;
  if (lock) snprintf(lbl, sizeof lbl, "CW %2dwpm", cwWpm());
  else snprintf(lbl, sizeof lbl, "CW  --  ");
  sprScope.setTextDatum(ML_DATUM);
  sprScope.setTextColor(lock ? C_AMBER : C_DIM);
  int lw = sprScope.drawString(lbl, 3, y + h / 2 + 1, 1) + 6;
  uint32_t total = cwOutCount;
  int n = min((int)((L.W - lw - 6) / 6), 63);
  if ((uint32_t)n > total) n = (int)total;
  char t[64];
  for (int k = 0; k < n; k++) t[k] = cwOut[(total - n + k) % sizeof(cwOut)];
  t[n] = 0;
  sprScope.setTextColor(C_TEXT);
  sprScope.drawString(t, 3 + lw, y + h / 2 + 1, 1);
}

void drawSpectrumPart() {
  const int W = L.W, sh = L.specH;
  float span = SPANS[S.spanIdx];
  float pxHz = span / W;
  sprScope.fillRect(0, 0, W, sh, C_BG);

  int lo, hi;
  passbandHz(lo, hi);
  int xa = W / 2 + (int)(lo / pxHz), xb = W / 2 + (int)(hi / pxHz);
  xa = constrain(xa, 0, W - 1); xb = constrain(xb, 0, W - 1);
  if (xb > xa) sprScope.fillRect(xa, 0, xb - xa, sh, C_PASS);

  float top = noiseFloor + 55, bot = noiseFloor - 8;
  int prevY = -1;
  for (int x = 0; x < W; x++) {
    if (isnan(spec[x])) { prevY = -1; continue; }
    int y = (sh - 1) - (int)((spec[x] - bot) * (sh - 1) / (top - bot));
    y = constrain(y, 0, sh - 1);
    sprScope.drawFastVLine(x, y, sh - y, C_SPECFIL);
    if (prevY >= 0) sprScope.drawLine(x - 1, prevY, x, y, C_ACCENT);
    else sprScope.drawPixel(x, y, C_ACCENT);
    prevY = y;
  }
  if (PEAK_S[S.peakIdx]) {                            // peak hold trace
    const uint16_t pc = th(rgb(235, 170, 60));
    int py0 = -1;
    for (int x = 0; x < W; x++) {
      if (isnan(pkDb[x])) { py0 = -1; continue; }
      int y = constrain((sh - 1) - (int)((pkDb[x] - bot) * (sh - 1) / (top - bot)), 0, sh - 1);
      if (py0 >= 0 && abs(y - py0) > 1) sprScope.drawLine(x - 1, py0, x, y, pc);
      else sprScope.drawPixel(x, y, pc);
      py0 = y;
    }
  }
  drawBandPlan(W, sh, pxHz);
  drawSpots(W, sh, pxHz);
  for (int y = 0; y < sh; y += 4) sprScope.drawFastVLine(W / 2, y, 2, rig.ptt ? C_RED : C_TEXT);

  char lbl[12];
  int halfK = (int)(span / 2000);
  sprScope.setTextColor(C_DIM);
  sprScope.setTextDatum(TL_DATUM);
  snprintf(lbl, sizeof lbl, "-%dk", halfK);
  sprScope.drawString(lbl, 2, 1, 1);
  sprScope.setTextDatum(TR_DATUM);
  snprintf(lbl, sizeof lbl, "+%dk", halfK);
  sprScope.drawString(lbl, W - 2, 1, 1);
  sprScope.drawFastHLine(0, sh - 1, W, C_GRID);

  // CW decoder: mark the tone it is following
  float tone = cwToneHz;
  if (cwOn && !isnan(tone)) {
    double center = ddsHz > 0 ? (double)ddsHz : (double)rig.freq;
    double trueHz = center + (S.inv ? -tone : tone);
    int tx = W / 2 + (int)((trueHz - (double)rig.freq) / pxHz);
    if (tx >= 3 && tx < W - 3) sprScope.fillTriangle(tx - 4, 0, tx + 4, 0, tx, 6, cwLocked ? C_AMBER : C_DIM);
  }
}

// After a tune the waterfall history slides sideways by the change, so signals stay where
// they are on the band and the picture is right at once instead of after a screenful of new
// lines; a span change, or a jump wider than the screen, clears it.
uint32_t wfFreqDrawn = 0;
int wfSpanDrawn = -1;
uint32_t wfRefHz() {                            // the dial the waterfall's lines belong to
  uint32_t v = tciStreamVfo;
  return (v && tciUp && !DEMO_MODE) ? v : rig.freq;
}
void wfRetune() {
  const uint32_t ref = wfRefHz();
  if (!sprScope.getBuffer() || !ref) return;
  const int W = L.W;
  if (wfFreqDrawn == ref && wfSpanDrawn == S.spanIdx) return;
  float pxHz = (float)SPANS[S.spanIdx] / W;
  bool onScreen = screen == SCR_MAIN && wfMode() && panelCtl < 0;
  long dx = wfFreqDrawn ? lroundf(((double)wfFreqDrawn - (double)ref) / pxHz) : W;
  if (wfSpanDrawn != S.spanIdx || labs(dx) >= W) {
    wfFreqDrawn = ref; wfSpanDrawn = S.spanIdx;
    for (int x = 0; x < W; x++) { spec[x] = NAN; pkDb[x] = NAN; }
    wfStatsInit = false;
    if (onScreen) scopeReset = dScope = true;
    else sprScope.fillSprite(C_BG);
    return;
  }
  if (dx == 0) return;                          // less than a pixel: wait until it adds up
  wfFreqDrawn = (uint32_t)((double)wfFreqDrawn - dx * (double)pxHz);
  const int sh = L.specH, wh = L.scoH - sh;
  sprScope.setScrollRect(0, sh, W, wh - cwStripH(), C_BG);
  sprScope.scroll((int)dx, 0);
  sprScope.clearScrollRect();
  if (dx > 0) {                                 // the spectrum and peaks move with it
    for (int x = W - 1; x >= 0; x--) { int s2 = x - dx; spec[x] = s2 >= 0 ? spec[s2] : NAN; pkDb[x] = s2 >= 0 ? pkDb[s2] : NAN; pkMs[x] = s2 >= 0 ? pkMs[s2] : 0; }
  } else {
    for (int x = 0; x < W; x++) { int s2 = x - dx; spec[x] = s2 < W ? spec[s2] : NAN; pkDb[x] = s2 < W ? pkDb[s2] : NAN; pkMs[x] = s2 < W ? pkMs[s2] : 0; }
  }
  if (onScreen) {
    drawSpectrumPart();
    drawCwStrip();
    sprScope.pushSprite(0, L.scoY);
  }
}

// new waterfall row in rowDb[] (dB per pixel, NAN = outside the IQ bandwidth)
void wfLine() {
  if (!sprScope.getBuffer()) return;          // memory lent out; it comes back shortly
  wfRetune();
  const int W = L.W;
  float sum = 0; int n = 0;
  for (int x = 0; x < W; x++) if (!isnan(rowDb[x])) { sum += rowDb[x]; n++; }
  if (n) {
    float mean = sum / n;
    noiseFloor = wfStatsInit ? noiseFloor * 0.92f + mean * 0.08f : mean;
  }
  for (int x = 0; x < W; x++) {
    if (isnan(rowDb[x])) spec[x] = NAN;
    else spec[x] = (wfStatsInit && !isnan(spec[x])) ? spec[x] * 0.55f + rowDb[x] * 0.45f : rowDb[x];
  }
  if (PEAK_S[S.peakIdx]) {
    uint32_t now = millis(), hold = PEAK_S[S.peakIdx] * 1000UL;
    for (int x = 0; x < W; x++) {
      if (isnan(spec[x])) { pkDb[x] = NAN; continue; }
      if (!wfStatsInit || isnan(pkDb[x]) || spec[x] >= pkDb[x]) { pkDb[x] = spec[x]; pkMs[x] = now; }
      else if (now - pkMs[x] > hold) pkDb[x] = max(spec[x], pkDb[x] - 1.5f);   // fall back gently
    }
  }
  wfStatsInit = true;
  if (screen != SCR_MAIN || !wfMode()) return;

  const int sh = L.specH, wh = L.scoH - sh;
  const float wfBlack = noiseFloor + 2 + WF_BLACK[S.wfBlk], wfRange = WF_CONTRAST[S.wfCon];
  sprScope.setScrollRect(0, sh, W, wh - cwStripH(), C_BG);
  sprScope.scroll(0, 1);
  for (int x = 0; x < W; x++) {
    uint16_t c = isnan(rowDb[x]) ? C_BG : heat((rowDb[x] - wfBlack) / wfRange);
    sprScope.drawPixel(x, sh, c);
  }
  drawSpectrumPart();
  drawCwStrip();
  if (panelCtl < 0) sprScope.pushSprite(0, L.scoY);
}

// convert the FFT power spectrum to one row of pixels around the dial
void fftToRow() {
  const int W = L.W;
  float binHz = (float)iqRate / FFT_N;
  float pxHz = (float)SPANS[S.spanIdx] / W;
  const double ref = (double)wfRefHz();
  double center = ddsHz > 0 ? (double)ddsHz : ref;
  double dialOff = ref - center;
  for (int x = 0; x < W; x++) {
    float fLo = (float)(dialOff + (x - W / 2) * pxHz);
    float fHi = fLo + pxHz;
    if (S.inv) { float a = -fHi; fHi = -fLo; fLo = a; }
    int b0 = (int)floorf(fLo / binHz + 0.5f);
    int b1 = (int)floorf(fHi / binHz + 0.5f);
    if (b1 < b0) b1 = b0;
    float best = 0; bool any = false;
    for (int b = b0; b <= b1; b++) {
      if (b <= -FFT_N / 2 || b >= FFT_N / 2) continue;
      int idx = b < 0 ? b + FFT_N : b;
      if (!any || pwShared[idx] > best) best = pwShared[idx];
      any = true;
    }
    rowDb[x] = any ? 10.0f * log10f(best + 1e-20f) : NAN;
  }
  fftPending = false;
  wfLine();
}

// demo: a few drifting carriers and SSB signals on noise
// demo: a synthetic CW signal ("CQ CQ DE N0CALL K") at 20 WPM for the decoder
void demoCw() {
  static const char* text = "CQ CQ DE N0CALL N0CALL K   ";
  static int ci = 0, ei = 0, remain = 0;
  static bool keyed = false;
  static char elems[16];
  static int nel = 0;
  static uint32_t last = 0;
  if (!cwOn) return;
  cwToneHz = 600;                                   // pretend tone offset
  uint32_t now = millis();
  int blocks = (int)((now - last) / CW_BLOCK_MS);
  if (blocks <= 0) return;
  last += (uint32_t)(blocks * CW_BLOCK_MS);
  if (blocks > 40) blocks = 40;
  const int dit = 12;                               // 60 ms = 20 WPM
  for (int b = 0; b < blocks; b++) {
    if (remain <= 0) {
      if (ei >= nel) {                              // next character
        char c = text[ci++ % strlen(text)];
        nel = 0; ei = 0;
        if (c == ' ') { elems[nel++] = 'w'; }
        else for (const MorseEntry& m : MORSE) if (m.ch == c) { for (const char* q = m.code; *q; q++) { elems[nel++] = *q; elems[nel++] = 'g'; } elems[nel - 1] = 'c'; break; }
      }
      char e = elems[ei++];
      keyed = (e == '.' || e == '-');
      remain = e == '.' ? dit : e == '-' ? 3 * dit : e == 'g' ? dit : e == 'c' ? 3 * dit : 4 * dit;
    }
    remain--;
    float noise = (float)random(0, 100) / 100.0f;
    cwBlock(keyed ? 25.0f + noise : noise * 1.5f);
  }
}

void demoRow() {
  static float t = 0;
  t += 0.05f;
  const int W = L.W;
  float pxHz = (float)SPANS[S.spanIdx] / W;
  for (int x = 0; x < W; x++) {
    double absF = rig.freq + (x - W / 2) * (double)pxHz;
    long k = lround(absF / 3000.0);
    double cf = k * 3000.0 + ((k * 7919L) % 1200) - 600;
    float level = -110 + random(-40, 40) / 10.0f;
    float on = sinf(t * 0.7f + k);
    if (on > 0.15f) {
      double d = fabs(absF - cf);
      double bw = (k % 3 == 0) ? 1300.0 : 70.0;
      if (d < bw) level = max(level, (float)(-72 + 18 * on - (d / bw) * 10 + random(-30, 30) / 10.0f));
    }
    rowDb[x] = level;
  }
  wfLine();
}
