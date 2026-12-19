// M5Stack Tab5 screen: the world map with day, twilight and night (the grey line), and the
// "who heard me" page: PSK Reporter receivers on the map, plus RBN skimmers.
// (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
uint16_t rgb5(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }

void mapXY(const R& m, double lat, double lon, int& x, int& y) {
  x = m.x + (int)((lon + 180.0) * m.w / 360.0);
  y = m.y + (int)((90.0 - lat) * m.h / 180.0);
}

void drawWorldMapT5(const R& m) {
  uint16_t pal[3][2];                                  // [day, twilight, night][sea, land]
  if (nightT5) {
    uint16_t P[3][2] = {{rgb5(18, 3, 2), rgb5(64, 14, 10)}, {rgb5(12, 2, 2), rgb5(44, 10, 7)}, {rgb5(7, 1, 1), rgb5(28, 6, 4)}};
    memcpy(pal, P, sizeof pal);
  } else {
    uint16_t P[3][2] = {{rgb5(16, 26, 38), rgb5(52, 70, 88)}, {rgb5(9, 14, 22), rgb5(32, 43, 56)}, {rgb5(3, 5, 9), rgb5(17, 23, 31)}};
    memcpy(pal, P, sizeof pal);
  }
  double slat = 0, slon = 0;
  bool sun = sunPos(slat, slon);
  const double D = M_PI / 180.0;
  static float colCos[W];
  if (sun) for (int px = 0; px < m.w; px++) colCos[px] = cosf((float)(((px + 0.5) * 360.0 / m.w - 180.0 - slon) * D));
  float sd = sinf(slat * D), cd = cosf(slat * D);
  for (int py = 0; py < m.h; py++) {
    int li = py * WORLD_H / m.h;
    float phi = (float)((90.0 - (py + 0.5) * 180.0 / m.h) * D);
    float sp = sinf(phi) * sd, cp = cosf(phi) * cd;
    int runX = 0;
    uint16_t runC = 0;
    for (int px = 0; px <= m.w; px++) {
      uint16_t c = 0;
      if (px < m.w) {
        int lit = 0;
        if (sun) { float se = sp + cp * colCos[px]; lit = se > 0 ? 0 : (se > -0.105f ? 1 : 2); }
        c = pal[lit][worldLand(px * WORLD_W / m.w, li) ? 1 : 0];
      }
      if (px == 0) { runC = c; continue; }
      if (px == m.w || c != runC) { tft.drawFastHLine(m.x + runX, m.y + py, px - runX, runC); runX = px; runC = c; }
    }
  }
  for (int lon = -150; lon < 180; lon += 30) {          // graticule, 30 degrees
    int x = m.x + (lon + 180) * m.w / 360;
    for (int y = m.y; y < m.y + m.h; y += 4) tft.drawPixel(x, y, EDGE);
  }
  for (int lat = -60; lat <= 60; lat += 30) {
    int y = m.y + (90 - lat) * m.h / 180;
    for (int x = m.x; x < m.x + m.w; x += 4) tft.drawPixel(x, y, EDGE);
  }
  tft.drawRect(m.x, m.y, m.w, m.h, EDGE);
  if (sun) {
    int x, y;
    mapXY(m, slat, slon, x, y);
    tft.fillCircle(x, y, 8, nightT5 ? rgb5(255, 150, 40) : rgb5(253, 208, 3));
    tft.drawCircle(x, y, 11, nightT5 ? rgb5(150, 70, 20) : rgb5(160, 130, 20));
  }
  double la, lo;
  if (gridToLatLon(myGrid, la, lo)) {                    // our own station
    int x, y;
    mapXY(m, la, lo, x, y);
    tft.drawFastHLine(x - 9, y, 19, TEXT);
    tft.drawFastVLine(x, y - 9, 19, TEXT);
    tft.drawCircle(x, y, 5, AMBER);
  }
}

// ---- who heard me ----
void drawHeardT5() {
  page = PG_HEARD;
  heardDirty = false;
  heardDrawnAt = millis();
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Who heard me", "Update");
  const int footH = 70, avail = H - TITLE_H - footH - 12;
  int mw = min(W - 32, avail * 2), mh = mw / 2;
  R m = {(W - mw) / 2, TITLE_H + 6, mw, mh};
  drawWorldMapT5(m);
  int n = heardCopy();
  for (int k = 0; k < n; k++) {                          // weakest first, so the strong ones end on top
    int best = -1;
    for (int j = 0; j < n; j++) if (heardSnap[j].hz != 1 && (best < 0 || heardSnap[j].snr < heardSnap[best].snr)) best = j;
    if (best < 0) break;
    HeardRx& h = heardSnap[best];
    if (!isnan(h.lat)) {
      int x, y;
      mapXY(m, h.lat, h.lon, x, y);
      tft.fillCircle(x, y, 5, h.snr >= -5 ? GREEN : (h.snr >= -15 ? AMBER : RED));
      tft.drawCircle(x, y, 5, BG);
    }
    h.hz = 1;
  }
  // footer: how many, and the farthest
  heardCopy();
  double la, lo;
  bool me = gridToLatLon(myGrid, la, lo);
  int far = -1;
  double farKm = 0;
  for (int i = 0; i < n && me; i++) {
    if (isnan(heardSnap[i].lat)) continue;
    double km = gcKm(la, lo, heardSnap[i].lat, heardSnap[i].lon);
    if (km > farKm) { farKm = km; far = i; }
  }
  char line[120];
  if (far >= 0) {
    double d = S.miles ? farKm * 0.621371 : farKm;
    snprintf(line, sizeof line, "%d stations heard you in the last 30 minutes   farthest: %s, %d %s (%d dB)", n,
             heardSnap[far].call, (int)lround(d), S.miles ? "mi" : "km", heardSnap[far].snr);
  } else snprintf(line, sizeof line, "%s", heardStatus);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(n ? TEXT : DIM, BG);
  tft.drawString(line, W / 2, H - footH / 2 - 4);
  tft.endWrite();
}
void onHeardPress(int x, int y) {
  if (hitBack(x, y)) { drawAll(); return; }
  if (hitRight(x, y)) { heardWant = true; snprintf(heardStatus, sizeof heardStatus, "asking PSK Reporter..."); drawHeardT5(); }
}
}  // namespace t5
