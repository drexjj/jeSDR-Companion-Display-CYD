// M5Stack Tab5 screen: spectrum and waterfall at the full 1280-pixel width, from the core's TCI
// IQ stream (pwShared / fftPending), with tap-to-tune and drag-to-tune.
// (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
const int SC_Y = BODY_Y, SC_H = BODY_H, SPEC_H = 120, WF_Y = SC_Y + SPEC_H, WF_H = SC_H - SPEC_H;
const int DG_WF_H = 84;                          // the digital modes' waterfall strip (ui_tab5/digi.h)
bool digiLayout(); void digiPoll(bool force); void digiStripTap(int x); int digiTxHz();
M5Canvas spc(&tft), wfc(&tft);
float row[W], spec[W], pkDbT5[W];
uint32_t pkMsT5[W];
uint16_t line[W];
bool specInit = false;
float noise = -100;
uint32_t wfFreq = 0;             // the dial the waterfall's rows belong to
int wfSpan = -1;
bool scopeOk = false;
// The waterfall sprite is a ring of rows: the newest is at wfTop, older ones below it, wrapping
// round. A new row overwrites the oldest in place, instead of moving 1.2 MB down by one line.
int wfTop = 0;
uint32_t scRows = 0, scDrawUs = 0, scPushUs = 0;   // for the [ui] log line
bool scopeRedraw = true;
char t5Note[96] = "";                     // a short message over the spectrum, for 4 s
uint32_t t5NoteAt = 0;         // draw the scope area again (after a full redraw)

// the dial as the IQ stream knows it (TCI "vfo", in step with the samples); else rig.freq
uint32_t refHz() {
  uint32_t v = tciStreamVfo;
  return (v && tciUp && !DEMO_MODE) ? v : rig.freq;
}
float pxHz() { return (float)SPANS[S.spanIdx] / W; }

uint16_t heatColor(float t) {
  t = constrain(t, 0.0f, 1.0f);
  static const uint16_t DAY[5] = {0x0042, 0x1196, 0x2DBC, 0xF6A7, 0xF9E6};    // black, blue, cyan, yellow, red
  static const uint16_t NIGHT[5] = {0x0000, 0x4000, 0xA860, 0xFBC3, 0xFE8D};  // black to orange, for night
  const uint16_t* C = nightT5 ? NIGHT : DAY;
  static const float P[5] = {0, 0.25f, 0.55f, 0.80f, 1.0f};
  int i = 0;
  while (i < 3 && t > P[i + 1]) i++;
  float f = (t - P[i]) / (P[i + 1] - P[i]);
  uint16_t a = C[i], b = C[i + 1];
  int r = ((a >> 11) & 31) + (int)((((b >> 11) & 31) - ((a >> 11) & 31)) * f);
  int g = ((a >> 5) & 63) + (int)((((b >> 5) & 63) - ((a >> 5) & 63)) * f);
  int bl = (a & 31) + (int)(((b & 31) - (a & 31)) * f);
  return (uint16_t)((r << 11) | (g << 5) | bl);
}

void scopeBegin() {
  spc.setColorDepth(16); spc.setPsram(true);
  wfc.setColorDepth(16); wfc.setPsram(true);
  scopeOk = spc.createSprite(W, SPEC_H) && wfc.createSprite(W, WF_H);
  if (scopeOk) { spc.fillSprite(BG); wfc.fillSprite(BG); }
  for (int x = 0; x < W; x++) spec[x] = pkDbT5[x] = NAN;
}

// the dial moved (or the span changed): slide the history so signals stay put on the band
bool scopeRetune() {                             // true when the picture changed
  uint32_t ref = refHz();
  if (!scopeOk || !ref || (wfFreq == ref && wfSpan == S.spanIdx)) return false;
  long dx = wfFreq ? lroundf(((double)wfFreq - (double)ref) / pxHz()) : W;
  if (wfSpan != S.spanIdx || labs(dx) >= W) {
    wfFreq = ref; wfSpan = S.spanIdx;
    wfc.fillSprite(BG);
    wfTop = 0;
    for (int x = 0; x < W; x++) spec[x] = NAN;
    specInit = false;
    return true;
  }
  if (!dx) return false;
  wfFreq = (uint32_t)((double)wfFreq - dx * (double)pxHz());
  wfc.scroll((int)dx, 0);
  if (dx > 0) { for (int x = W - 1; x >= 0; x--) spec[x] = x - dx >= 0 ? spec[x - dx] : NAN; }
  else        { for (int x = 0; x < W; x++)      spec[x] = x - dx < W ? spec[x - dx] : NAN; }
  return true;
}

// FFT power spectrum -> one row of dB values around the dial
void buildRow() {
  float binHz = (float)iqRate / FFT_N, ph = pxHz();
  double ref = refHz(), center = ddsHz > 0 ? (double)ddsHz : ref, dialOff = ref - center;
  for (int x = 0; x < W; x++) {
    float fLo = (float)(dialOff + (x - W / 2) * ph), fHi = fLo + ph;
    if (S.inv) { float a = -fHi; fHi = -fLo; fLo = a; }
    int b0 = (int)floorf(fLo / binHz + 0.5f), b1 = (int)floorf(fHi / binHz + 0.5f);
    if (b1 < b0) b1 = b0;
    float best = 0; bool any = false;
    for (int b = b0; b <= b1; b++) {
      if (b <= -FFT_N / 2 || b >= FFT_N / 2) continue;
      float p = pwShared[b < 0 ? b + FFT_N : b];
      if (!any || p > best) best = p;
      any = true;
    }
    row[x] = any ? 10.0f * log10f(best + 1e-20f) : NAN;
  }
  fftPending = false;
}

void demoRowT5() {                               // demo: drifting carriers and SSB-wide signals
  static float t = 0;
  t += 0.05f;
  float ph = pxHz();
  for (int x = 0; x < W; x++) {
    double absF = rig.freq + (x - W / 2) * (double)ph;
    long k = lround(absF / 3000.0);
    double cf = k * 3000.0 + ((k * 7919L) % 1200) - 600;
    float level = -110 + random(-40, 40) / 10.0f;
    float on = sinf(t * 0.7f + k);
    if (on > 0.15f) {
      double d = fabs(absF - cf), bw = (k % 3 == 0) ? 1300.0 : 70.0;
      if (d < bw) level = max(level, (float)(-72 + 18 * on - (d / bw) * 10 + random(-30, 30) / 10.0f));
    }
    row[x] = level;
  }
}

void drawSpectrum() {
  float ph = pxHz();
  uint32_t ref = wfFreq ? wfFreq : refHz();
  spc.fillSprite(BG);
  // passband (HPSDR: with its shift and RIT; drag its edges to set the width, inside it to shift it)
  int lo, hi;
  rxPassbandHz(lo, hi);
  int x0 = W / 2 + (int)(lo / ph), x1 = W / 2 + (int)(hi / ph);
  spc.fillRect(min(x0, x1), 0, max(abs(x1 - x0), 2), SPEC_H, nightT5 ? 0x1000 : 0x10A4);
  // frequency grid and labels
  uint32_t span = SPANS[S.spanIdx], tick = span >= 192000 ? 20000 : span >= 96000 ? 10000 : (span >= 24000 ? 5000 : (span >= 12000 ? 2000 : 1000));
  double left = (double)ref - span / 2.0;
  spc.setFont(&fonts::FreeSans9pt7b);
  spc.setTextDatum(top_center);
  spc.setTextColor(DIM);
  for (uint32_t f = (uint32_t)(left / tick + 1) * tick; f < left + span; f += tick) {
    int x = (int)((f - left) / ph);
    spc.drawFastVLine(x, 22, SPEC_H - 22, EDGE);
    char b[16];
    snprintf(b, sizeof b, "%.0f", f / 1000.0);
    spc.drawString(b, x, 2);
  }
  // the trace, filled underneath. The fill is written straight into the sprite a row at a time:
  // column by column (drawFastVLine) every pixel lands in a different cache line of PSRAM.
  const float top = noise + 50, range = 70;   // dB shown: noise-20 .. noise+50
  static int16_t yt[W];
  for (int x = 0; x < W; x++)
    yt[x] = isnan(spec[x]) ? SPEC_H : constrain(22 + (int)((top - spec[x]) / range * (SPEC_H - 24)), 22, SPEC_H - 1);
  uint16_t* buf = (uint16_t*)spc.getBuffer();
  const int stride = spc.width();
  if (buf && stride == W) {
    uint16_t fc = nightT5 ? 0x3000 : 0x1A49;
    fc = (uint16_t)((fc >> 8) | (fc << 8));      // the sprite's byte order
    for (int y = 22; y < SPEC_H; y++) {
      uint16_t* p = buf + y * stride;
      for (int x = 0; x < W; x++) if (y >= yt[x]) p[x] = fc;
    }
  } else
    for (int x = 0; x < W; x++) if (yt[x] < SPEC_H) spc.drawFastVLine(x, yt[x], SPEC_H - yt[x], nightT5 ? 0x3000 : 0x1A49);
  for (int x = 1; x < W; x++)
    if (yt[x] < SPEC_H && yt[x - 1] < SPEC_H) spc.drawLine(x - 1, yt[x - 1], x, yt[x], nightT5 ? 0xFB00 : 0x9F5F);
  // peak hold (SETUP > Peak hold)
  if (PEAK_S[S.peakIdx]) {
    int py = -1;
    for (int x = 0; x < W; x++) {
      if (isnan(pkDbT5[x])) { py = -1; continue; }
      int y = constrain(22 + (int)((top - pkDbT5[x]) / range * (SPEC_H - 24)), 22, SPEC_H - 1);
      if (py >= 0) spc.drawLine(x - 1, py, x, y, AMBER);
      py = y;
    }
  }
  // band plan strip (SETUP > Band plan): CW, narrow digital, phone
  int reg = bandPlanRegion();
  if (reg) {
    const BpSeg* tb = reg == 1 ? BP_R1 : (reg == 2 ? BP_R2 : BP_R3);
    static const uint16_t BC[4] = {0x48A2, 0x33DB, 0xDCC3, 0x3509};
    int runX = 0; uint8_t runK = 255;
    for (int x = 0; x <= W; x++) {
      uint8_t k = x < W ? bandPlanKind(tb, (double)ref + (x - W / 2) * (double)ph) : 254;
      if (k != runK) { if (runK < 4 && x > runX) spc.fillRect(runX, 18, x - runX, 4, BC[runK]); runK = k; runX = x; }
    }
  }
  // HPSDR: the manual notch, and the transmitter when it's off the dial (split, XIT)
  if (hpsdrMode()) {
    for (int k = 0; k < 4; k++) {
      if (!notchRf[k]) continue;
      int nx = W / 2 + (int)(((int64_t)notchRf[k] - (int64_t)rig.freq) / ph);
      if (nx >= 0 && nx < W) {
        int nw = max(3, (int)(80 / ph));
        spc.fillRect(nx - nw / 2, 22, nw, SPEC_H - 22, nightT5 ? 0x5000 : 0x8800);
        spc.setFont(&fonts::FreeSansBold9pt7b);
        spc.setTextDatum(top_center);
        spc.setTextColor(RED);
        spc.drawString("N", nx, 24);
      }
    }
    uint32_t tx = (CTL[C_SPLIT].on && splitTxHz) ? splitTxHz : rig.freq;
    int64_t txOff = (int64_t)tx + xitNow() - (int64_t)rig.freq;
    if (txOff) {
      int tx_ = W / 2 + (int)(txOff / ph);
      if (tx_ >= 0 && tx_ < W) {
        for (int y = 22; y < SPEC_H; y += 8) spc.drawFastVLine(tx_, y, 4, AMBER);   // dashed
        spc.setFont(&fonts::FreeSansBold9pt7b);
        spc.setTextDatum(top_center);
        spc.setTextColor(AMBER);
        spc.drawString("TX", tx_, 24);
      }
    }
  }
  // the dial
  spc.drawFastVLine(W / 2, 22, SPEC_H - 22, RED);
  if (t5Note[0] && millis() - t5NoteAt < 4000) {
    spc.setFont(&fonts::FreeSansBold12pt7b);
    spc.setTextDatum(middle_center);
    int tw = spc.textWidth(t5Note) + 40;
    spc.fillRoundRect(W / 2 - tw / 2, SPEC_H / 2 - 22, tw, 44, 10, PANEL);
    spc.setTextColor(AMBER);
    spc.drawString(t5Note, W / 2, SPEC_H / 2);
  } else t5Note[0] = 0;
  spc.drawFastHLine(0, SPEC_H - 1, W, EDGE);
}

void addRow() {
  float sum = 0; int n = 0;
  for (int x = 0; x < W; x++) if (!isnan(row[x])) { sum += row[x]; n++; }
  if (n) noise = specInit ? noise * 0.92f + (sum / n) * 0.08f : sum / n;
  // the trace: each row blended into the last (HPSDR: SETUP > Averaging, off to high)
  static const float AVG_K[4] = {1.0f, 0.45f, 0.25f, 0.12f};
  float k = hpsdrMode() ? AVG_K[S.avgHp & 3] : 0.45f;
  for (int x = 0; x < W; x++)
    spec[x] = isnan(row[x]) ? NAN : ((specInit && !isnan(spec[x])) ? spec[x] * (1 - k) + row[x] * k : row[x]);
  if (PEAK_S[S.peakIdx]) {
    uint32_t now = millis(), hold = PEAK_S[S.peakIdx] * 1000UL;
    for (int x = 0; x < W; x++) {
      if (isnan(spec[x])) { pkDbT5[x] = NAN; continue; }
      if (isnan(pkDbT5[x]) || spec[x] >= pkDbT5[x]) { pkDbT5[x] = spec[x]; pkMsT5[x] = now; }
      else if (now - pkMsT5[x] > hold) pkDbT5[x] = max(spec[x], pkDbT5[x] - 1.5f);
    }
  }
  specInit = true;
  const float black = noise + 2 + WF_BLACK[S.wfBlk], range = WF_CONTRAST[S.wfCon];
  for (int x = 0; x < W; x++) {
    uint16_t c = isnan(row[x]) ? BG : heatColor((row[x] - black) / range);
    line[x] = (uint16_t)((c >> 8) | (c << 8));                  // byte order for pushImage
  }
  wfTop = (wfTop + WF_H - 1) % WF_H;            // over the oldest row
  wfc.pushImage(0, wfTop, W, 1, (const lgfx::swap565_t*)line);
}

// the waterfall, newest row at the top, onto the screen at y (h rows shown)
void pushWf(int y, int h) {
  tft.setClipRect(0, y, W, h);
  wfc.pushSprite(0, y - wfTop);                  // the newest rows ..
  if (wfTop) wfc.pushSprite(0, y + WF_H - wfTop); // .. then the older ones that wrapped round
  tft.clearClipRect();
}

// ---- decoded CW along the bottom of the waterfall (CW DEC on), like the CYD's strip ----
// Tap it to zero-beat the signal being decoded.
const int CW_H = 56;
int cwStripY() { return SC_Y + SC_H - CW_H; }
uint32_t cwShownCount = 0xFFFFFFFF;
bool cwShownLock = false;
int cwShownWpm = -1;

void drawCwStripT5(bool force) {
  if (!cwOn) return;
  uint32_t total = cwOutCount;
  bool lock = cwLocked;
  int wpm = cwWpm();
  if (!force && total == cwShownCount && lock == cwShownLock && (!lock || wpm == cwShownWpm)) return;
  cwShownCount = total; cwShownLock = lock; cwShownWpm = wpm;
  const int y = cwStripY();
  tft.startWrite();
  tft.fillRect(0, y, W, CW_H, PANEL);
  tft.drawFastHLine(0, y, W, EDGE);
  char lbl[20];
  if (lock) snprintf(lbl, sizeof lbl, "CW %d WPM", wpm); else strcpy(lbl, "CW  --");
  tft.setFont(&fonts::FreeSansBold12pt7b);
  tft.setTextDatum(middle_left);
  tft.setTextColor(lock ? AMBER : DIM, PANEL);
  tft.drawString(lbl, 16, y + CW_H / 2);
  const int tx = 180;                             // the text, newest on the right
  tft.setFont(&fonts::FreeMonoBold18pt7b);
  int cw = tft.textWidth("M");
  int n = cw > 0 ? (W - tx - 16) / cw : 40;
  if (n > 63) n = 63;
  if ((uint32_t)n > total) n = (int)total;
  char t[64];
  for (int k = 0; k < n; k++) t[k] = cwOut[(total - n + k) % sizeof(cwOut)];
  t[n] = 0;
  tft.setTextColor(TEXT, PANEL);
  tft.drawString(t, tx, y + CW_H / 2 + 2);
  tft.endWrite();
}

bool scopeLive() {
  if (!S.wf) return false;
  if (DEMO_MODE) return true;
  return iqLastMs && millis() - iqLastMs < 3000;
}

int scopeH() { return digiLayout() ? (isFtxMode() ? 0 : DG_WF_H) : SC_H; }   // digital: a strip (FTx: none, nothing to drag)

void drawScopeIdle() {
  int h = scopeH();
  tft.fillRect(0, SC_Y, W, h, BG);
  tft.drawRect(8, SC_Y + 4, W - 16, h - 8, EDGE);
  tft.setFont(h < 120 ? &fonts::FreeSans12pt7b : &fonts::FreeSans18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(DIM, BG);
  tft.drawString(!S.wf ? "Waterfall is off (web page settings)" : "Waterfall: waiting for the IQ stream from jeSDR (TCI)",
                 W / 2, SC_Y + h / 2);
}

// the digital layouts' strip: the newest rows of the waterfall, the passband, the transmit offset.
// Composed off screen and pushed in one piece, so the markers don't flicker over the rows.
M5Canvas dsc(&tft);
bool dscOk = false, dscTried = false;
void drawDigiStrip() {
  const int h = DG_WF_H;
  if (!dscTried) {
    dscTried = true;
    dsc.setColorDepth(16);
    dsc.setPsram(true);
    dscOk = dsc.createSprite(W, h);
  }
  lgfx::LovyanGFX* g = dscOk ? (lgfx::LovyanGFX*)&dsc : (lgfx::LovyanGFX*)&tft;
  int y0 = dscOk ? 0 : SC_Y;
  if (dscOk) { wfc.pushSprite(&dsc, 0, -wfTop); if (wfTop) wfc.pushSprite(&dsc, 0, WF_H - wfTop); }
  else pushWf(SC_Y, h);
  float ph = pxHz();
  int lo, hi;
  passbandHz(lo, hi);
  int x0 = W / 2 + (int)(lo / ph), x1 = W / 2 + (int)(hi / ph);
  g->drawFastVLine(constrain(x0, 0, W - 1), y0, h, ACCENT);
  g->drawFastVLine(constrain(x1, 0, W - 1), y0, h, ACCENT);
  g->drawFastVLine(W / 2, y0, h, RED);
  int tx = digiTxHz();
  if (tx > 0) {
    int x = W / 2 + (int)((!strcmp(curMode(), "LSB") ? -tx : tx) / ph);
    if (x >= 6 && x < W - 6) g->fillTriangle(x - 7, y0, x + 7, y0, x, y0 + 10, AMBER);
  }
  g->drawFastHLine(0, y0 + h - 1, W, EDGE);
  if (dscOk) dsc.pushSprite(0, SC_Y);
}

// called from uiLoop(); true when it drew
bool scopePoll() {
  static bool wasLive = false, idleDrawn = false;
  if (digiLayout() && isFtxMode()) {               // FTx: no waterfall; the slot map and panels (digi.h)
    digiPoll(scopeRedraw);
    scopeRedraw = false;
    wasLive = false; idleDrawn = false;
    return false;
  }
  bool live = scopeLive() && scopeOk;
  if (!live) {
    bool redraw = wasLive || !idleDrawn || scopeRedraw;
    if (redraw) { drawScopeIdle(); idleDrawn = true; scopeRedraw = false; }
    wasLive = false;
    digiPoll(redraw);                             // the digital panels work without the waterfall
    return false;
  }
  idleDrawn = false;
  bool moved = scopeRetune();
  bool got = false;
  if (DEMO_MODE) {
    static uint32_t last = 0;
    if (millis() - last >= WF_LINE_MS) { last = millis(); demoRowT5(); got = true; }
  } else if (fftPending) { buildRow(); got = true; }
  if (got) addRow();
  static bool cwWas = false;
  bool force = false;
  if (cwOn != cwWas) { cwWas = cwOn; scopeRedraw = true; }   // the strip came or went
  if (got || moved || !wasLive || scopeRedraw) {
    force = scopeRedraw || !wasLive;
    scopeRedraw = false;
    if (digiLayout()) {                           // a strip, and the mode's panels under it
      drawDigiStrip();
      digiPoll(force);
      wasLive = true;
      return got;
    }
    uint32_t t0 = micros();
    drawSpectrum();
    uint32_t t1 = micros();
    spc.pushSprite(0, SC_Y);
    pushWf(WF_Y, cwOn ? WF_H - CW_H : WF_H);      // (above the CW strip when it's on)
    scRows++; scDrawUs += t1 - t0; scPushUs += micros() - t1;
  }
  drawCwStripT5(force);
  wasLive = true;
  return got;
}

// ---- touch on the scope: tap to tune there, drag sideways to tune by the drag ----
bool scDown = false, scDrag = false;
int scX0 = 0, scY0 = 0;
uint32_t scF0 = 0, scSentAt = 0;
bool inScope(int y) { return y >= SC_Y && y < SC_Y + scopeH(); }

// HPSDR, on the spectrum (not the waterfall): a drag that starts on an edge of the passband moves
// that edge, one inside it shifts it; a finger held still for 0.6 s sets the manual notch there
// (or takes it away). Elsewhere a drag tunes and a tap tunes to the spot, as always.
void showNote(const char* s);                     // (ui_tab5/controls.h)
int scEdge = 0;                                   // 1 low edge, 2 high edge, 3 the whole passband
int scLo0 = 0, scHi0 = 0;
uint32_t scPressAt = 0;
bool filterGestures(int y) { return hpsdrMode() && y < WF_Y && !digiLayout() && scopeLive(); }

void scopePress(int x, int y) {
  scDown = true; scDrag = false; scX0 = x; scY0 = y; scF0 = rig.freq; scPressAt = millis(); scEdge = 0;
  if (!filterGestures(y)) return;
  float ph = pxHz();
  int r = ritNow();
  filterEdgesHz(scLo0, scHi0);
  int x0 = W / 2 + (int)((scLo0 + r) / ph), x1 = W / 2 + (int)((scHi0 + r) / ph);
  const int G = 24;                               // how near an edge a finger has to land
  bool nearLo = abs(x - x0) <= G, nearHi = abs(x - x1) <= G;
  if (nearLo && nearHi) scEdge = x < (x0 + x1) / 2 ? 1 : 2;   // narrow: the nearer side
  else if (nearLo) scEdge = 1;
  else if (nearHi) scEdge = 2;
  else if (x > x0 && x < x1) scEdge = 3;
}
void scopeMove(int x) {
  if (!scDown || locked) return;
  if (!scDrag && abs(x - scX0) > 14) scDrag = true;
  if (!scDrag || millis() - scSentAt < 50) return;
  scSentAt = millis();
  if (scEdge) {                                   // the filter, not the dial
    float ph = pxHz();
    int hz = (int)((x - W / 2) * ph) - ritNow(), d = (int)((x - scX0) * ph);
    if (scEdge == 1) hpSetEdges(hz, scHi0);
    else if (scEdge == 2) hpSetEdges(scLo0, hz);
    else hpSetEdges(scLo0 + d, scHi0 + d);
    return;
  }
  int64_t f = (int64_t)scF0 - (int64_t)((x - scX0) * pxHz());
  setFreq((uint32_t)((f + 5) / 10 * 10));
}
void scopeRelease(int x) {
  if (scDown && !scDrag && filterGestures(scY0) && millis() - scPressAt >= 600) {   // held: a manual notch
    float ph = pxHz();
    int hit = -1, free_ = -1;
    for (int k = 0; k < 4; k++) {
      if (!notchRf[k]) { if (free_ < 0) free_ = k; continue; }
      int nx = W / 2 + (int)(((int64_t)notchRf[k] - (int64_t)rig.freq) / ph);
      if (abs(x - nx) < 30) hit = k;
    }
    if (hit >= 0) { notchRf[hit] = 0; showNote("notch off"); }
    else {
      if (free_ < 0) { for (int k = 0; k < 3; k++) notchRf[k] = notchRf[k + 1]; free_ = 3; }   // four already: the oldest goes
      notchRf[free_] = (uint32_t)((int64_t)rig.freq + (int64_t)((x - W / 2) * ph));
      char b[48];
      snprintf(b, sizeof b, "notch at %.3f kHz (hold on it to remove)", notchRf[free_] / 1000.0);
      showNote(b);
    }
    scDown = scDrag = false; scEdge = 0;
    return;
  }
  if (scEdge && scDrag) { scDown = scDrag = false; scEdge = 0; return; }
  scEdge = 0;
  if (scDown && !scDrag && cwOn && scY0 >= cwStripY()) { if (!locked) zeroBeat(); scDown = false; return; }   // the CW strip
  if (scDown && !scDrag && digiLayout()) { digiStripTap(x); scDown = false; return; }   // the transmit offset
  if (scDown && !scDrag && !locked && scopeLive()) {
    int64_t f = (int64_t)rig.freq + (int64_t)((x - W / 2) * pxHz());
    setFreq((uint32_t)((f + 5) / 10 * 10));
  }
  scDown = scDrag = false;
}
}  // namespace t5

bool wfMode() { return t5::scopeLive(); }
