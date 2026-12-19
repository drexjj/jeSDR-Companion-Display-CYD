// Waterfall colors, band-plan strip and spot labels on the scope (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// waterfall color ramp: black -> dark blue -> cyan -> yellow -> red
uint16_t heat(float t) {
  t = constrain(t, 0.0f, 1.0f);
  uint16_t c0 = rgb(4, 8, 20), c1 = rgb(16, 50, 110), c2 = rgb(40, 180, 230), c3 = rgb(245, 215, 60), c4 = rgb(250, 60, 50);
  if (nightTheme) { c0 = rgb(6, 0, 0); c1 = rgb(64, 6, 4); c2 = rgb(170, 30, 12); c3 = rgb(255, 120, 24); c4 = rgb(255, 210, 110); }
  if (t < 0.25f) return lerp565(c0, c1, t / 0.25f);
  if (t < 0.55f) return lerp565(c1, c2, (t - 0.25f) / 0.30f);
  if (t < 0.80f) return lerp565(c2, c3, (t - 0.55f) / 0.25f);
  return lerp565(c3, c4, (t - 0.80f) / 0.20f);
}

// thin colored strip along the bottom of the spectrum, plus FT8/FT4 sub-band brackets
void drawBandPlan(int W, int sh, float pxHz) {
  int reg = bandPlanRegion();
  if (!reg || rig.freq == 0) return;
  const BpSeg* t = reg == 1 ? BP_R1 : (reg == 2 ? BP_R2 : BP_R3);
  static const uint16_t COL[4] = {rgb(70, 22, 22), rgb(50, 120, 220), rgb(220, 155, 30), rgb(55, 160, 75)};
  const int y = sh - 4;
  int runX = 0;
  uint8_t runK = 255;
  for (int x = 0; x <= W; x++) {
    uint8_t k = x < W ? bandPlanKind(t, (double)rig.freq + (x - W / 2) * (double)pxHz) : 254;
    if (k != runK) {
      if (runK < 4 && x > runX) sprScope.fillRect(runX, y, x - runX, 3, th(COL[runK]));
      runK = k;
      runX = x;
    }
  }
  sprScope.setTextDatum(BL_DATUM);
  for (int m = 0; m < 2; m++) {
    const uint32_t* d = m ? FT4_DIALS : FT8_DIALS;
    int n = m ? sizeof FT4_DIALS / sizeof FT4_DIALS[0] : sizeof FT8_DIALS / sizeof FT8_DIALS[0];
    for (int i = 0; i < n; i++) {
      int xa = W / 2 + (int)(((double)d[i] - (double)rig.freq) / pxHz);
      int xb = W / 2 + (int)(((double)d[i] + 3000 - (double)rig.freq) / pxHz);
      if (xb < 0 || xa >= W) continue;
      int a = max(xa, 0), b = min(xb, W - 1);
      uint16_t c = th(m ? rgb(200, 120, 230) : rgb(250, 210, 90));
      sprScope.drawFastHLine(a, y - 2, b - a + 1, c);
      if (xa >= 0) sprScope.drawFastVLine(xa, y - 4, 3, c);
      if (xb < W) sprScope.drawFastVLine(xb, y - 4, 3, c);
      if (b - a >= 20 && sh >= 40) {               // room for text under the spot labels
        sprScope.setTextColor(c);
        sprScope.drawString(m ? "FT4" : "FT8", a + 2, y - 4, 1);
      }
    }
  }
}

void drawSpots(int W, int sh, float pxHz) {
  spotHitN = 0;
  if ((!S.pota && !S.cluster) || !rig.freq) return;
  Spot* snap = spotScratch;
  int n = spotSnapshot(snap);
  if (!n) return;
  for (int i = 1; i < n; i++) {               // sort by frequency
    Spot t = snap[i];
    int j = i - 1;
    while (j >= 0 && snap[j].hz > t.hz) { snap[j + 1] = snap[j]; j--; }
    snap[j + 1] = t;
  }
  const int rowH = 9, y0 = 10;
  int rows = constrain((sh - (sh >= 40 ? 26 : 16)) / rowH, 1, 4);   // stay above the band-plan strip
  int rowEnd[4] = {-99, -99, -99, -99};
  uint32_t now = millis();
  sprScope.setTextDatum(TL_DATUM);
  for (int i = 0; i < n; i++) {
    const Spot& sp = snap[i];
    int x = W / 2 + (int)(((double)sp.hz - (double)rig.freq) / pxHz);
    if (x < 0 || x >= W) continue;
    bool old = now - sp.ms > sp.life / 2;
    uint16_t c = th(sp.src == SP_POTA ? (old ? rgb(40, 120, 70) : rgb(90, 225, 125))
                  : sp.src == SP_CLUSTER ? (old ? rgb(50, 105, 140) : rgb(110, 205, 255))
                                         : (old ? rgb(95, 100, 110) : rgb(200, 205, 215)));
    int tw = strlen(sp.call) * 6;
    int lx = x + 2;
    if (lx + tw > W) lx = x - 1 - tw;        // flip to the left at the right edge
    int r = 0;
    while (r < rows && rowEnd[r] >= lx - 3) r++;
    int y = y0 + (r < rows ? r : rows - 1) * rowH;
    sprScope.drawFastVLine(x, y, rowH - 1, c);
    if (r >= rows) continue;                  // no room for the call: tick only
    sprScope.setTextColor(c);
    sprScope.drawString(sp.call, lx, y, 1);
    rowEnd[r] = max(lx + tw, x);
    if (spotHitN < 24) spotHits[spotHitN++] = {(int16_t)min(lx, x), (int16_t)max(lx + tw, x), (int16_t)y,
                                               (int16_t)(y + rowH), sp.hz, sp.txHz};
  }
}

// settings that change how the waterfall reads: start its level statistics again
void uiWaterfallReset() { wfStatsInit = false; }
