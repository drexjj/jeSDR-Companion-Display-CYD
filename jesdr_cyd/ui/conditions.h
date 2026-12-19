// Conditions screen (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Conditions screen: grayline map, solar numbers and band ratings (tap the clock)
// ============================================================================
uint32_t condDrawn = 0;

void drawCond() {
  condDrawn = millis();
  solarDirty = false;
  tft.fillScreen(C_BG);
  drawTitleBar("Conditions", "Close", "Refresh");
  SolarData sd;
  bool have = solarSnap(sd);
  char st[72];
  portENTER_CRITICAL(&solarMux);
  strcpy(st, solarStatus);
  portEXIT_CRITICAL(&solarMux);

  // the map: left two thirds in landscape, full width in portrait
  int top = TITLE_H + 4;
  Rect m;
  if (L.portrait) { int w = L.W - 4; m = {2, (int16_t)top, (int16_t)w, (int16_t)(w / 2)}; }
  else {
    int w = (L.W * 5 / 8) & ~1;
    int maxH = L.H - top - 6 - 5 * 15 - 14;     // leave room for the band table and the footer
    if (w / 2 > maxH) w = maxH * 2;
    m = {2, (int16_t)top, (int16_t)w, (int16_t)(w / 2)};
  }
  drawWorldMap(m, true);

  double la, lo, slat, slon;
  bool me = gridToLatLon(myGrid, la, lo);
  bool sun = sunPos(slat, slon);
  int lit = -1;                                  // our station: 0 day, 1 grayline, 2 night
  if (me) {
    int x, y;
    heardToXY(m, la, lo, x, y);
    tft.drawFastHLine(x - 5, y, 11, C_TEXT);
    tft.drawFastVLine(x, y - 5, 11, C_TEXT);
    if (sun) { double se = sunSinElev(la, lo, slat, slon); lit = se > 0.105 ? 0 : (se > -0.105 ? 1 : 2); }
  }

  // solar numbers: right of the map, or under it in portrait
  int cx = L.portrait ? 6 : m.x + m.w + 8, cy = L.portrait ? m.y + m.h + 6 : top + 2;
  int colW = L.portrait ? (L.W - 12) / 2 : L.W - cx - 4;
  char t[40];
  auto item = [&](int i, const char* label, const char* val, uint16_t col) {
    int x = L.portrait ? cx + (i % 2) * colW : cx;
    int y = L.portrait ? cy + (i / 2) * 16 : cy + i * 16;
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(label, x, y + 4, 1);
    tft.setTextColor(col, C_BG);
    tft.drawString(val, x + (colW >= 110 ? 52 : 44), y, 2);
  };
  const char* here[3] = {"daylight", "grayline", "dark"};
  uint16_t hereCol[3] = {C_TEXT, C_AMBER, C_DIM};
  int n = 0;
  if (have) {
    snprintf(t, sizeof t, "%d", sd.sfi); item(n++, "SFI", t, C_TEXT);
    snprintf(t, sizeof t, "%d", sd.ssn); item(n++, "Spots", t, C_TEXT);
    snprintf(t, sizeof t, "%d", sd.a); item(n++, "A", t, sd.a >= 30 ? C_RED : (sd.a >= 16 ? C_AMBER : C_TEXT));
    snprintf(t, sizeof t, "%d", sd.k); item(n++, "K", t, sd.k >= 5 ? C_RED : (sd.k >= 3 ? C_AMBER : C_GREEN));
    item(n++, "X-ray", sd.xray[0] ? sd.xray : "--", sd.xray[0] == 'X' ? C_RED : (sd.xray[0] == 'M' ? C_AMBER : C_TEXT));
    item(n++, "Noise", sd.noise[0] ? sd.noise : "--", C_TEXT);
  }
  int rows = L.portrait ? (n + 1) / 2 : n;

  // band ratings
  int ty = L.portrait ? cy + rows * 16 + 6 : m.y + m.h + 6;
  int rowH = 15;
  if (ty + 5 * rowH > L.H - 12) rowH = max(11, (L.H - 12 - ty) / 5);
  int c0 = 6, c1 = L.W * 2 / 5, c2 = L.W * 7 / 10;
  bool dayNow = lit == 0 || lit == 1;
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(lit >= 0 ? hereCol[lit] : C_DIM, C_BG);   // the band column's heading says if it's day here
  tft.drawString(lit >= 0 ? (String(here[lit]) + " here").c_str() : "Band", c0, ty, 1);
  tft.setTextColor(lit >= 0 && dayNow ? C_ACCENT : C_DIM, C_BG);
  tft.drawString("Day", c1, ty, 1);
  tft.setTextColor(lit >= 0 && !dayNow ? C_ACCENT : C_DIM, C_BG);
  tft.drawString("Night", c2, ty, 1);
  static const char* RATE[4] = {"--", "Poor", "Fair", "Good"};
  for (int i = 0; i < 4; i++) {
    int y = ty + (i + 1) * rowH - 2;
    tft.setTextColor(C_TEXT, C_BG);
    tft.drawString(SOLAR_BANDS[i], c0, y, 2);
    for (int k = 0; k < 2; k++) {
      int r = have ? sd.band[i][k] : 0;
      uint16_t col = r == 3 ? C_GREEN : (r == 2 ? C_AMBER : (r == 1 ? C_RED : C_DIM));
      tft.setTextColor(col, C_BG);
      tft.drawString(RATE[r], k ? c2 : c1, y, 2);
    }
  }
  // footer: source, age or what went wrong
  tft.setTextDatum(BC_DATUM);
  tft.setTextColor(st[0] ? C_AMBER : C_DIM, C_BG);
  String foot = st[0] ? String(st) : (have ? String("hamqsl.com  ") + sd.updated
                                           : String(S.solar ? "fetching from hamqsl.com..." : "Solar data is off in SETUP"));
  tft.drawString(fitText(foot, L.W - 8, 1), L.W / 2, L.H - 2, 1);
}

void showCond() {
  screen = SCR_COND;
  panelCtl = -1;
  SolarData sd;
  if (S.solar && !solarSnap(sd)) solarWant = true;
  drawCond();
}

void onCondPress(int x, int y) {
  if (y >= TITLE_H) return;
  if (x < 72) showMain();
  else if (x > L.W - 72) {
    if (!S.solar) return;
    solarWant = true;
    setSolarStatus("refreshing...");
    drawCond();
  }
}
