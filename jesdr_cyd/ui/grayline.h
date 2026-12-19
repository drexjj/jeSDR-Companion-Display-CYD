// Sun position and the grayline map (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Sun position and the world map with day and night (the grayline)
// ============================================================================
// Subsolar point now, from the Astronomical Almanac's low-precision formulas (good to
// better than a degree, plenty for a map).
bool sunPos(double& lat, double& lon) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;            // no clock yet
  const double R = M_PI / 180.0;
  double d = (now - 946728000.0) / 86400.0;      // days since 2000-01-01 12:00 UTC
  double g = fmod(357.529 + 0.98560028 * d, 360.0) * R;
  double q = fmod(280.459 + 0.98564736 * d, 360.0);
  double lam = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * R;
  double e = (23.439 - 0.00000036 * d) * R;
  double ra = atan2(cos(e) * sin(lam), cos(lam)) / R;
  double gmst = fmod(280.46061837 + 360.98564736629 * d, 360.0);
  lat = asin(sin(e) * sin(lam)) / R;
  lon = fmod(ra - gmst + 540.0, 360.0) - 180.0;
  if (lon < -180) lon += 360;
  return true;
}

// sine of the sun's elevation at a place (> 0 day, below -0.105 = more than 6 degrees down)
double sunSinElev(double lat, double lon, double slat, double slon) {
  const double R = M_PI / 180.0;
  return sin(lat * R) * sin(slat * R) + cos(lat * R) * cos(slat * R) * cos((lon - slon) * R);
}

void drawWorldMap(const Rect& m, bool shade) {
  // [0] day, [1] twilight (sun up to 6 degrees down), [2] night; sea then land
  uint16_t pal[3][2];
  if (nightTheme) {
    uint16_t P[3][2] = {{rgb(18, 3, 2), rgb(64, 14, 10)}, {rgb(12, 2, 2), rgb(44, 10, 7)}, {rgb(7, 1, 1), rgb(28, 6, 4)}};
    memcpy(pal, P, sizeof pal);
  } else {
    uint16_t P[3][2] = {{rgb(16, 26, 38), rgb(52, 70, 88)}, {rgb(9, 14, 22), rgb(32, 43, 56)}, {rgb(3, 5, 9), rgb(17, 23, 31)}};
    memcpy(pal, P, sizeof pal);
  }
  double slat = 0, slon = 0;
  bool sun = shade && sunPos(slat, slon);
  const double R = M_PI / 180.0;
  float* colCos = sun ? (float*)malloc(m.w * sizeof(float)) : nullptr;   // freed below
  if (colCos) for (int px = 0; px < m.w; px++) colCos[px] = cosf((float)(((px + 0.5) * 360.0 / m.w - 180.0 - slon) * R));
  float sd = sinf(slat * R), cd = cosf(slat * R);
  for (int py = 0; py < m.h; py++) {
    int li = py * WORLD_H / m.h;
    float phi = (float)((90.0 - (py + 0.5) * 180.0 / m.h) * R);
    float sp = sinf(phi) * sd, cp = cosf(phi) * cd;
    int runX = 0;
    uint16_t runC = 0;
    for (int px = 0; px <= m.w; px++) {
      uint16_t c = 0;
      if (px < m.w) {
        int lit = 0;
        if (colCos) {
          float se = sp + cp * colCos[px];
          lit = se > 0 ? 0 : (se > -0.105f ? 1 : 2);
        }
        c = pal[lit][worldLand(px * WORLD_W / m.w, li) ? 1 : 0];
      }
      if (px == 0) { runC = c; continue; }
      if (px == m.w || c != runC) {
        tft.drawFastHLine(m.x + runX, m.y + py, px - runX, runC);
        runX = px;
        runC = c;
      }
    }
  }
  free(colCos);
  for (int lon = -150; lon < 180; lon += 30) {          // graticule, 30 degrees
    int x = m.x + (lon + 180) * m.w / 360;
    for (int y = m.y; y < m.y + m.h; y += 3) tft.drawPixel(x, y, C_GRID);
  }
  for (int lat = -60; lat <= 60; lat += 30) {
    int y = m.y + (90 - lat) * m.h / 180;
    for (int x = m.x; x < m.x + m.w; x += 3) tft.drawPixel(x, y, C_GRID);
  }
  tft.drawRect(m.x, m.y, m.w, m.h, C_EDGE);
  if (sun) {                                            // the sun, overhead here
    int x, y;
    heardToXY(m, slat, slon, x, y);
    int r = m.w >= 400 ? 5 : 4;
    tft.fillCircle(x, y, r, nightTheme ? rgb(255, 150, 40) : rgb(253, 208, 3));
    tft.drawCircle(x, y, r + 2, nightTheme ? rgb(150, 70, 20) : rgb(160, 130, 20));
  }
}
