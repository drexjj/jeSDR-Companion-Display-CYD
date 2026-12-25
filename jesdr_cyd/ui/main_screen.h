// Main screen drawing (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Main screen drawing
// ============================================================================
struct DigitBox { int16_t x0, x1; uint32_t place; };
DigitBox digits[10];
int nDigits = 0;

void drawButton(const Rect& r, const char* caption, const char* value) {
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, C_PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, C_ACCENT);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  tft.drawString(caption, r.x + r.w / 2, r.y + 3, 1);
  tft.setFreeFont(&FreeSansBold9pt7b);
  tft.setTextColor(C_TEXT);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(value, r.x + r.w / 2, r.y + r.h / 2 + 5);
  tft.setTextFont(1);
}

void drawHeader() {
  int b = bandIndex(rig.freq);
  drawButton(L.band, "BAND", b >= 0 ? BANDS[b].name : "--");
  drawButton(L.mode, "MODE", curMode());
  if (L.ptt.w) {                                   // push to talk: red while transmitting
    bool k = webAudioKeyed();
    uint16_t col = webAudioUp() ? C_RED : C_EDGE;
    tft.fillRoundRect(L.ptt.x, L.ptt.y, L.ptt.w, L.ptt.h, 6, k ? C_RED : C_PANEL);
    tft.drawRoundRect(L.ptt.x, L.ptt.y, L.ptt.w, L.ptt.h, 6, col);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(k ? C_TEXT : col, k ? C_RED : C_PANEL);
    tft.drawString(k ? "TX" : "PTT", L.ptt.x + L.ptt.w / 2, L.ptt.y + L.ptt.h / 2, 4);
  }
  // Draw into the sprite, or straight onto the screen on boards without PSRAM (and while a
  // sprite is missing). Directly, nothing is cleared first: the digits overwrite themselves
  // with their background, so the frequency doesn't flicker.
  bool spr = sprFreq.getBuffer() != nullptr;
  lgfx::LovyanGFX& g = spr ? (lgfx::LovyanGFX&)sprFreq : (lgfx::LovyanGFX&)tft;
  const int ox = spr ? 0 : L.freq.x, oy = spr ? 0 : L.freq.y;
  if (spr) g.fillRect(ox, oy, L.freq.w, L.freq.h, C_BG);
  char big[12], small[6];
  uint32_t f = rig.freq;
  snprintf(big, sizeof big, "%lu.%03lu", (unsigned long)(f / 1000000), (unsigned long)((f / 1000) % 1000));
  snprintf(small, sizeof small, ".%03lu", (unsigned long)(f % 1000));

  g.setFreeFont(&FreeSansBold18pt7b);
  int wb = g.textWidth(big);
  g.setFreeFont(&FreeSansBold12pt7b);
  int ws = g.textWidth(small);

  int x = L.portrait ? (L.freq.w - wb - ws) / 2 : L.freq.w - 6 - wb - ws;
  const int base = 30;
  uint16_t col = rig.ptt ? C_RED : (locked ? C_DIM : C_TEXT);

  int totalDigits = 3;
  for (const char* p = big; *p; p++) if (isdigit(*p)) totalDigits++;
  uint32_t place = 1;
  for (int i = 1; i < totalDigits; i++) place *= 10;

  nDigits = 0;
  const int x0 = x, xEnd = x + wb + ws;
  if (!spr) {
    if (x0 > 0) g.fillRect(ox, oy, x0, L.freq.h, C_BG);
    if (xEnd < L.freq.w) g.fillRect(ox + xEnd, oy, L.freq.w - xEnd, L.freq.h, C_BG);
    g.fillRect(ox + x0, oy + base + 3, xEnd - x0, 3, C_BG);   // the old step underline
    // the small digits' background is shorter than the big ones': clear above them
    g.fillRect(ox + x0 + wb, oy, ws, base - 15, C_BG);
  }
  g.setTextDatum(L_BASELINE);
  g.setTextColor(col, C_BG);
  const GFXfont* fonts[2] = {&FreeSansBold18pt7b, &FreeSansBold12pt7b};
  const char* parts[2] = {big, small};
  for (int part = 0; part < 2; part++) {
    g.setFreeFont(fonts[part]);
    for (const char* p = parts[part]; *p; p++) {
      char c[2] = {*p, 0};
      int w = g.textWidth(c);
      g.drawString(c, ox + x, oy + base);
      if (isdigit(*p)) {
        if (nDigits < 10) digits[nDigits++] = {(int16_t)x, (int16_t)(x + w), place};
        if (place == tuneStep) g.fillRect(ox + x + 1, oy + base + 3, w - 2, 3, C_ACCENT);
        place /= 10;
      }
      x += w;
    }
  }
  g.setTextFont(1);
  if (spr) sprFreq.pushSprite(L.freq.x, L.freq.y);
  else tft.setTextDatum(TL_DATUM);
}

void drawClock() {
  time_t now = time(nullptr);
  bool valid = now > 1700000000;
  struct tm u, l;
  char utc[12] = "--:--z", loc[20] = "local --:--";
  if (valid) {
    gmtime_r(&now, &u);
    localtime_r(&now, &l);
    snprintf(utc, sizeof utc, "%02d:%02dz", u.tm_hour, u.tm_min);
    snprintf(loc, sizeof loc, "local %02d:%02d", l.tm_hour, l.tm_min);
  }
  if (L.clock.w) {                               // portrait: clock block in the header
    const Rect& r = L.clock;
    tft.fillRect(r.x, r.y, r.w, r.h, C_BG);
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(C_TEXT, C_BG);
    tft.drawString(utc, r.x + r.w - 2, r.y + 1, 4);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(loc, r.x + r.w - 2, r.y + 26, 1);
  } else {                                       // landscape: right end of the status line
    int y = L.subY + L.subH / 2;
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(C_TEXT, C_BG);
    int w = tft.drawString(utc, L.W - 4, y, 2);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(loc + 6, L.W - 4 - w - 6, y, 2);   // "hh:mm" only
  }
}

int drawBadge(int x, int y, const char* txt, uint16_t col, int limit) {
  int w = textW(tft, txt, 1) + 8;
  if (x + w > limit) return x;
  tft.drawRoundRect(x, y - 6, w, 13, 3, col);
  tft.setTextColor(col, C_BG);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(txt, x + 4, y, 1);
  return x + w + 3;
}

void drawSub() {
  tft.fillRect(0, L.subY, L.W, L.subH, C_BG);
  tft.drawFastHLine(0, L.subY + L.subH - 1, L.W, C_GRID);
  int y = L.subY + L.subH / 2 - 1;
  int limit = L.clock.w ? L.W - 4 : L.W - 92;

  // link state
  uint16_t dot;
  const char* lbl;
  if (DEMO_MODE) { dot = C_AMBER; lbl = "DEMO"; }
  else if (rig.online) { dot = C_GREEN; lbl = wfMode() ? "IQ" : "LINK"; }
  else { dot = C_RED; lbl = WiFi.status() == WL_CONNECTED ? "NO RIG" : (wifiStuck ? "WI-FI STUCK: RESTART" : "NO WIFI"); }
  int x = 4;
  tft.fillCircle(x + 3, y, 3, dot);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  x += 10 + tft.drawString(lbl, x + 10, y, 1) + 6;
  battRect = {0, 0, 0, 0};
  if (battPct >= 0) {                              // the Tab5's battery; tap for Power
    char bb[16];
    snprintf(bb, sizeof bb, battChg ? "BAT %d%% CHG" : "BAT %d%%", battPct);
    int x0 = x;
    x = drawBadge(x, y, bb, battChg ? C_GREEN : (battPct < 15 ? C_RED : (battPct < 30 ? C_AMBER : C_DIM)), limit);
    if (x > x0) battRect = {(int16_t)(x0 - 4), (int16_t)L.subY, (int16_t)(x - x0 + 6), (int16_t)L.subH};
  }

  // status badges (a TX guard warning comes first so it always fits)
  if (guardAt) x = drawBadge(x, y, guardMsg, C_RED, limit);
  if (logToastAt && millis() - logToastAt < 10000) x = drawBadge(x, y, logToast, C_GREEN, limit);   // jeSDR logged an FT8 contact
  if (otaState == OTA_AVAIL) x = drawBadge(x, y, "UPDATE", C_GREEN, limit);
  char b[20];
  snprintf(b, sizeof b, "STEP %s", stepShort(tuneStep).c_str());
  x = drawBadge(x, y, b, C_ACCENT, limit);
  if (CTL[C_SPLIT].on) {
    if (splitTxHz && rig.freq) {
      snprintf(b, sizeof b, "SPLIT %+.1f", ((double)splitTxHz - (double)rig.freq) / 1000.0);
      x = drawBadge(x, y, b, C_AMBER, limit);
    } else x = drawBadge(x, y, "SPLIT", C_AMBER, limit);
  }
  if (CTL[C_RIT].on) { snprintf(b, sizeof b, "RIT%+d", CTL[C_RIT].offset); x = drawBadge(x, y, b, C_AMBER, limit); }
  if (CTL[C_XIT].on) { snprintf(b, sizeof b, "XIT%+d", CTL[C_XIT].offset); x = drawBadge(x, y, b, C_AMBER, limit); }
  if (supplyOk) {                                  // the radio's supply, from its INA260
    float v = supplyV;
    snprintf(b, sizeof b, "%.1fV %.1fA", v, (float)supplyA);
    x = drawBadge(x, y, b, v < 11.5f ? C_RED : (v < 12.2f ? C_AMBER : C_DIM), limit);
  }
  if (CTL[C_NR].on)    x = drawBadge(x, y, "NR", C_GREEN, limit);
  if (CTL[C_NB].on)    x = drawBadge(x, y, "NB", C_GREEN, limit);
  if (CTL[C_NOTCH].on) x = drawBadge(x, y, "ANF", C_GREEN, limit);
  if (CTL[C_AGC].known) { snprintf(b, sizeof b, "AGC %s", agcName((int)CTL[C_AGC].value)); x = drawBadge(x, y, b, C_DIM, limit); }
  if (locked) x = drawBadge(x, y, "LOCK", C_AMBER, limit);
  if (S.audio && L.ptt.w) x = drawBadge(x, y, "AUDIO", webAudioPlaying() ? C_GREEN : C_AMBER, limit);
  if (S.solar) {                                  // last: it gives way to everything above
    SolarData sd;
    if (solarSnap(sd)) {
      snprintf(b, sizeof b, "SFI %d K%d", sd.sfi, sd.k);
      x = drawBadge(x, y, b, sd.k >= 5 ? C_RED : (sd.k >= 3 ? C_AMBER : C_DIM), limit);
    }
  }

  drawClock();
}

void drawMeter() {
  bool spr = sprMeter.getBuffer() != nullptr;  // straight to the screen while the sprite is lent
  lgfx::LovyanGFX& g = spr ? (lgfx::LovyanGFX&)sprMeter : (lgfx::LovyanGFX&)tft;
  const int oy = spr ? 0 : L.mtrY;
  if (spr) g.fillRect(0, oy, L.W, L.mtrH, C_BG);   // directly: every part overwrites itself
  const int barY = oy + 10, barH = L.mtrH - 14, BW = L.barW;

  g.setTextDatum(TC_DATUM);
  const int marks[] = {-48, -36, -24, -12, 0, 20, 40};
  const char* labels[] = {"1", "3", "5", "7", "9", "+20", "+40"};
  for (int i = 0; i < 7; i++) {
    int x = dbToX(marks[i], BAR_X, BW);
    int lx = (i == 6) ? x - 8 : x;
    g.setTextColor(marks[i] > 0 ? C_RED : C_DIM, C_BG);
    g.drawString(labels[i], lx, oy + 1, 1);
    g.drawFastVLine(x, barY - 2, 2, C_EDGE);
  }
  int fillTo;
  if (rig.ptt) {
    float w = rig.watts < 0 ? 0 : rig.watts;
    fillTo = BAR_X + (int)(constrain(w / TX_MAX_WATTS, 0.0f, 1.0f) * (BW - 1));
  } else {
    fillTo = rig.strengthOk ? dbToX(rig.strength, BAR_X, BW) : BAR_X;
  }
  int s9x = dbToX(0, BAR_X, BW);
  // the bar's frame, then lit segments with their gaps, then the unlit rest
  g.fillRect(BAR_X, barY, BW, 2, C_PANEL);
  g.fillRect(BAR_X, barY + barH - 2, BW, 2, C_PANEL);
  g.drawFastVLine(BAR_X, barY + 2, barH - 4, C_PANEL);
  int x = BAR_X + 1;
  for (; x < fillTo; x += 4) {
    uint16_t c = rig.ptt ? C_RED : (x < s9x ? C_ACCENT : C_RED);
    g.fillRect(x, barY + 2, 3, barH - 4, c);
    g.drawFastVLine(x + 3, barY + 2, barH - 4, C_PANEL);
  }
  if (x < BAR_X + BW) g.fillRect(x, barY + 2, BAR_X + BW - x, barH - 4, C_PANEL);

  if (!rig.ptt && rig.strengthOk) {
    if (rig.strength >= peakDb || millis() - peakAt > 1500) { peakDb = rig.strength; peakAt = millis(); }
    g.fillRect(dbToX(peakDb, BAR_X, BW), barY + 1, 2, barH - 2, C_TEXT);
  }

  g.setTextDatum(TL_DATUM);
  char line2[20];
  int rx = L.readX;
  g.setTextPadding(L.W - rx);                      // each readout wipes what it replaces
  if (rig.ptt) {
    char line1[16];
    if (rig.watts >= 0) snprintf(line1, sizeof line1, "TX %.0fW", rig.watts);
    else snprintf(line1, sizeof line1, "TX");
    g.setTextColor(C_RED, C_BG);
    g.drawString(line1, rx, oy, 2);
    if (rig.swr > 0) snprintf(line2, sizeof line2, "SWR %.1f", rig.swr);
    else snprintf(line2, sizeof line2, "SWR --");
    g.setTextColor(rig.swr > 2.0f ? C_AMBER : C_DIM, C_BG);
    g.drawString(line2, rx, oy + L.mtrH - 9, 1);
  } else if (rig.strengthOk) {
    g.setTextColor(C_TEXT, C_BG);
    g.drawString(sUnits(rig.strength), rx, oy, 2);
    snprintf(line2, sizeof line2, "%d dBm", rig.strength - 73);
    g.setTextColor(C_DIM, C_BG);
    g.drawString(line2, rx, oy + L.mtrH - 9, 1);
  } else {
    g.setTextColor(C_DIM, C_BG);
    g.drawString("S --", rx, oy, 2);
    g.drawString(strengthUnsupported ? "no meter" : "", rx, oy + L.mtrH - 9, 1);
  }
  g.setTextPadding(0);
  if (spr) sprMeter.pushSprite(0, L.mtrY);
}

void drawHistoryScope() {
  if (!sprScope.getBuffer()) return;
  const int W = L.W, H = L.scoH;
  sprScope.fillSprite(C_BG);
  sprScope.drawRect(0, 0, W, H, C_EDGE);

  const int mapX = 44, mapW = W - 88, mapY = 7, mapH = 6;
  int b = bandIndex(rig.freq);
  sprScope.setTextDatum(ML_DATUM);
  if (b >= 0) {
    const Band& B = BANDS[b];
    char lo[10], hi[10];
    snprintf(lo, sizeof lo, "%.3f", B.lo / 1e6);
    snprintf(hi, sizeof hi, "%.3f", B.hi / 1e6);
    sprScope.setTextColor(C_DIM);
    sprScope.drawString(lo, 4, mapY + mapH / 2, 1);
    sprScope.setTextDatum(MR_DATUM);
    sprScope.drawString(hi, W - 4, mapY + mapH / 2, 1);
    sprScope.fillRoundRect(mapX, mapY, mapW, mapH, 3, C_PANEL);
    sprScope.drawRoundRect(mapX, mapY, mapW, mapH, 3, C_EDGE);
    int dx = mapX + (long)(rig.freq - B.lo) * (mapW - 1) / (B.hi - B.lo);
    uint16_t mc = rig.ptt ? C_RED : C_ACCENT;
    sprScope.drawFastVLine(dx, mapY - 3, mapH + 6, mc);
    sprScope.fillTriangle(dx - 4, 1, dx + 4, 1, dx, 5, mc);
  } else {
    sprScope.setTextColor(C_AMBER);
    sprScope.drawString("OUTSIDE HAM BANDS", 4, mapY + mapH / 2, 1);
  }

  const int gTop = 18, gH = H - gTop - 2;
  auto dbToY = [&](int db) { return gTop + gH - 1 - (long)(constrain(db, DB_MIN, DB_MAX) - DB_MIN) * (gH - 1) / (DB_MAX - DB_MIN); };
  const int grid[] = {-36, -18, 0, 20};
  for (int g : grid) {
    int y = dbToY(g);
    for (int x = 1; x < W - 1; x += 4) sprScope.drawPixel(x, y, C_GRID);
  }
  for (int i = 0; i < W; i++) {
    int idx = (histHead - W + i + 2 * HIST) % HIST;
    int db = hist[idx];
    if (db <= DB_MIN) continue;
    int y = dbToY(db);
    uint16_t c = histTx[idx] ? C_TXBG : heat(0.25f + 0.75f * (float)(db - DB_MIN) / (DB_MAX - DB_MIN));
    sprScope.drawFastVLine(i, y, gTop + gH - y, c);
    sprScope.drawPixel(i, y, histTx[idx] ? C_RED : C_TEXT);
  }
  sprScope.setTextDatum(TL_DATUM);
  sprScope.setTextColor(C_DIM);
  sprScope.drawString("S9", 4, dbToY(0) - 9, 1);
  sprScope.drawString("+20", 4, dbToY(20) - 9, 1);
  sprScope.setTextDatum(TR_DATUM);
  char ttl[24];
  snprintf(ttl, sizeof ttl, "SIGNAL %d s", W / 5);
  sprScope.drawString(ttl, W - 6, gTop + 2, 1);

  if (!rig.online && !DEMO_MODE) {
    int bw = min(200, W - 20);
    int bx = (W - bw) / 2, by = H / 2 - 17;
    sprScope.fillRoundRect(bx, by, bw, 34, 6, C_PANEL);
    sprScope.drawRoundRect(bx, by, bw, 34, 6, C_RED);
    sprScope.setTextDatum(MC_DATUM);
    sprScope.setTextColor(C_TEXT);
    const char* msg = !wifiConfigured() ? "Tap SETUP for Wi-Fi"
                    : (WiFi.status() == WL_CONNECTED ? "Waiting for jeSDR" : "Connecting to Wi-Fi");
    sprScope.drawString(msg, W / 2, by + 10, 2);
    sprScope.setTextColor(C_DIM);
    sprScope.drawString(S.host + ":" + RIG_PORT, W / 2, by + 26, 1);
  } else if (S.wf && !DEMO_MODE) {
    sprScope.setTextDatum(BR_DATUM);
    sprScope.setTextColor(C_DIM);
    sprScope.drawString("waterfall: waiting for TCI IQ", W - 6, H - 4 - cwStripH(), 1);
  }
  drawCwStrip();
  sprScope.pushSprite(0, L.scoY);
}

void drawScope() {
  if (!sprScope.getBuffer()) return;
  if (wfMode()) {
    // the waterfall draws itself line by line; here we only reset the area
    sprScope.fillSprite(C_BG);
    drawSpectrumPart();
    drawCwStrip();
    sprScope.pushSprite(0, L.scoY);
  } else {
    drawHistoryScope();
  }
}

void drawTileBox(int i, int y, int h, const char* caption, uint16_t edge, uint16_t fill) {
  int x = 2 + i * (L.tileW + 2);
  tft.fillRoundRect(x, y, L.tileW, h, 5, fill);
  tft.drawRoundRect(x, y, L.tileW, h, 5, edge);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(C_DIM, fill);
  tft.drawString(caption, x + L.tileW / 2, y + 3, 1);
}

int tileCx(int i) { return 2 + i * (L.tileW + 2) + L.tileW / 2; }

void drawNav() {
  int y = L.tileY, h = L.tileH, cy = y + h / 2 + 4, cx;
  uint16_t arrow = locked ? C_DIM : C_TEXT;
  drawTileBox(0, y, h, "TUNE", C_EDGE, C_PANEL);
  cx = tileCx(0);
  tft.fillTriangle(cx - 7, cy, cx + 7, cy - 7, cx + 7, cy + 7, arrow);

  drawTileBox(1, y, h, "FREQ", C_EDGE, C_PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(locked ? C_DIM : C_ACCENT, C_PANEL);
  tft.drawString("123", tileCx(1), cy, 2);

  drawTileBox(2, y, h, "TUNE", C_EDGE, C_PANEL);
  cx = tileCx(2);
  tft.fillTriangle(cx + 7, cy, cx - 7, cy - 7, cx - 7, cy + 7, arrow);

  drawTileBox(3, y, h, "LOCK", locked ? C_AMBER : C_EDGE, C_PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(locked ? C_AMBER : C_DIM, C_PANEL);
  tft.drawString(locked ? "ON" : "OFF", tileCx(3), cy, 2);

  drawTileBox(4, y, h, "SETUP", C_EDGE, C_PANEL);
  cx = tileCx(4);
  for (int k = -1; k <= 1; k++) tft.fillRoundRect(cx - 9, cy + k * 5 - 1, 18, 3, 1, C_TEXT);
}

void drawCtlRow() {
  const Page& pg = curPages()[pageIdx];
  int y = L.ctlY, h = L.ctlH, cy = y + h / 2 + 4;
  for (int i = 0; i < 4; i++) {
    int id = pageCtl(pg, i);
    int x = 2 + i * (L.tileW + 2);
    if (id < 0) {
      tft.fillRoundRect(x, y, L.tileW, h, 5, C_BG);
      tft.drawRoundRect(x, y, L.tileW, h, 5, C_GRID);
      continue;
    }
    bool sup = ctlSupported(id), act = ctlActive(id), sel = panelCtl == id;
    CtlKind k = CTL[id].kind;
    uint16_t onCol = (k == K_FUNC || k == K_TCIFUNC || k == K_LOCAL || k == K_ACTION || k == K_CYCLE || k == K_CONFLAG) ? C_GREEN : C_AMBER;
    uint16_t fill = sel ? C_PASS : C_PANEL;
    uint16_t edge = sel ? C_ACCENT : (act ? onCol : C_EDGE);
    drawTileBox(i, y, h, CTL[id].label, edge, fill);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(!sup ? C_EDGE : (act ? onCol : C_TEXT), fill);
    tft.drawString(ctlValue(id, false), tileCx(i), cy, 2);
  }
  // page selector
  drawTileBox(4, y, h, "PAGE", C_ACCENT, C_PANEL);
  int cx = tileCx(4);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_ACCENT, C_PANEL);
  tft.drawString(pg.name, cx, cy - 2, 2);
  for (int k = 0; k < NPAGES; k++) {
    int dx = cx - (NPAGES - 1) * 4 + k * 8;
    if (k == pageIdx) tft.fillCircle(dx, y + h - 5, 2, C_ACCENT);
    else tft.drawCircle(dx, y + h - 5, 2, C_EDGE);
  }
}

// ----- adjust panel (opens over the scope area) -----
const int P_TITLE = 24;
int panelBtnH() { return L.portrait ? 44 : 32; }
int panelBtnCount(int id) { return CTL[id].kind == K_OFFSET ? 4 : 2; }

Rect panelBar() {
  int avail = L.scoH - P_TITLE - panelBtnH() - 8;
  int bh = min(avail, 24);
  int y = L.scoY + P_TITLE + (avail - bh) / 2 + 1;
  Rect r = {8, (int16_t)y, (int16_t)(L.W - 16), (int16_t)bh};
  return r;
}

Rect panelBtn(int id, int i) {
  int n = panelBtnCount(id);
  int w = (L.W - 4) / n;
  Rect r = {(int16_t)(2 + i * w), (int16_t)(L.scoY + L.scoH - panelBtnH() - 3), (int16_t)(w - 2), (int16_t)panelBtnH()};
  return r;
}

Rect panelClose() {
  Rect r = {(int16_t)(L.W - 36), (int16_t)(L.scoY + 2), 34, 22};
  return r;
}

void drawPanel() {
  if (panelCtl < 0 || screen != SCR_MAIN) return;
  const Ctl& c = CTL[panelCtl];
  tft.fillRect(0, L.scoY, L.W, L.scoH, C_PANEL);
  tft.drawRect(0, L.scoY, L.W, L.scoH, C_ACCENT);

  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  int lw = tft.drawString(c.label, 8, L.scoY + 13, 2);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(ctlValue(panelCtl, true), 8 + lw + 10, L.scoY + 13, 2);

  Rect x = panelClose();
  tft.drawRoundRect(x.x, x.y, x.w, x.h, 4, C_EDGE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  tft.drawString("X", x.x + x.w / 2, x.y + x.h / 2, 2);

  Rect b = panelBar();
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 4, C_BG);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 4, C_EDGE);
  if (c.kind == K_OFFSET) {
    float t = constrain((c.offset - c.minV) / (c.maxV - c.minV), 0.0f, 1.0f);
    int cx = b.x + b.w / 2, vx = b.x + 2 + (int)(t * (b.w - 4));
    int a = min(cx, vx), w = abs(vx - cx);
    if (w) tft.fillRect(a, b.y + 3, w, b.h - 6, c.on ? C_AMBER : C_EDGE);
    tft.drawFastVLine(cx, b.y + 2, b.h - 4, C_DIM);
  } else {
    float mn, mx, step;
    levelRange(c, mn, mx, step);
    float t = constrain((c.value - mn) / (mx - mn), 0.0f, 1.0f);
    int w = (int)(t * (b.w - 4));
    if (w > 0) tft.fillRoundRect(b.x + 2, b.y + 2, w, b.h - 4, 3, C_ACCENT);
  }

  const char* labels[4] = {"-", "+", c.on ? "ON" : "OFF", "CLR"};
  for (int i = 0; i < panelBtnCount(panelCtl); i++) {
    Rect r = panelBtn(panelCtl, i);
    bool hot = (i == 2 && c.on);
    uint16_t fill = hot ? C_AMBER : C_KEY;
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, C_EDGE);
    tft.setTextColor(hot ? C_BG : C_TEXT, fill);
    tft.drawString(labels[i], r.x + r.w / 2, r.y + r.h / 2, i < 2 ? 4 : 2);
  }
}

void redrawMain() {
  if (dHeader) { drawHeader(); dHeader = false; }
  if (dSub)    { drawSub();    dSub = false; }
  if (dMeter)  { drawMeter();  dMeter = false; }
  if (panelCtl >= 0) {
    if (dPanel) { drawPanel(); dPanel = false; }
    dScope = scopeRepaint = false;
  } else if (dScope || scopeRepaint) {
    bool wm = wfMode();
    if (!wm) drawHistoryScope();
    else if (lastWfMode != wm || scopeReset) drawScope();
    else if (scopeRepaint && sprScope.getBuffer()) sprScope.pushSprite(0, L.scoY);
    dScope = scopeRepaint = scopeReset = false;
  }
  if (dCtl)    { drawCtlRow(); dCtl = false; }
  if (dTiles)  { drawNav();    dTiles = false; }
}

void showMain() {
  screen = SCR_MAIN;
  tft.fillScreen(C_BG);
  dHeader = dSub = dMeter = dScope = dTiles = dCtl = true;
  dPanel = panelCtl >= 0;
  lastWfMode = !wfMode();          // force a scope reset
  redrawMain();
  lastWfMode = wfMode();
}
