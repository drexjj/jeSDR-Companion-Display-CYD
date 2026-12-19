// Who heard me map (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Who heard me: a world map of PSK Reporter receivers, plus RBN skimmers
// ============================================================================
const int HEARD_FOOT_H = 30;
HeardRx heardSnap[HEARD_MAX];                 // one copy for drawing (the fetch runs on the other core)

int heardCopy() {
  portENTER_CRITICAL(&heardMux);
  int n = heardN;
  memcpy(heardSnap, heard, n * sizeof(HeardRx));
  portEXIT_CRITICAL(&heardMux);
  return n;
}

Rect heardMapRect() {
  int top = TITLE_H + 2, avail = L.H - top - HEARD_FOOT_H - 2;
  int w = L.W, h = w / 2;
  if (h > avail) { h = avail; w = h * 2; }
  Rect r = {(int16_t)((L.W - w) / 2), (int16_t)top, (int16_t)w, (int16_t)h};
  return r;
}

void heardToXY(const Rect& m, double lat, double lon, int& x, int& y) {
  x = m.x + (int)((lon + 180.0) * m.w / 360.0);
  y = m.y + (int)((90.0 - lat) * m.h / 180.0);
}

uint16_t snrColor(int snr) { return snr >= -5 ? C_GREEN : (snr >= -15 ? C_AMBER : C_RED); }

double gcKm(double la1, double lo1, double la2, double lo2) {
  const double d2r = M_PI / 180.0;
  double p1 = la1 * d2r, p2 = la2 * d2r, dl = (lo2 - lo1) * d2r;
  double a = sin((p2 - p1) / 2) * sin((p2 - p1) / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
  return 2 * 6371.0 * atan2(sqrt(a), sqrt(1 - a));
}

void drawHeardMap() {
  Rect m = heardMapRect();
  drawWorldMap(m, true);                         // with day and night

  int n = heardCopy();
  HeardRx* snap = heardSnap;
  int r = m.w >= 600 ? 3 : 2;
  for (int i = 0; i < n; i++) {                        // weakest first, so strong ones end on top
    int best = -1;
    for (int j = 0; j < n; j++) if (snap[j].hz != 1 && (best < 0 || snap[j].snr < snap[best].snr)) best = j;
    if (best < 0) break;
    HeardRx& h = snap[best];
    if (!isnan(h.lat)) {
      int x, y;
      heardToXY(m, h.lat, h.lon, x, y);
      tft.fillCircle(x, y, r, snrColor(h.snr));
      tft.drawCircle(x, y, r, C_BG);
    }
    h.hz = 1;                                          // drawn
  }
  double la, lo;
  if (gridToLatLon(myGrid, la, lo)) {                  // our own station
    int x, y;
    heardToXY(m, la, lo, x, y);
    tft.drawFastHLine(x - 5, y, 11, C_TEXT);
    tft.drawFastVLine(x, y - 5, 11, C_TEXT);
    tft.drawCircle(x, y, 3, th(rgb(253, 208, 3)));
  }
}

void drawHeardFooter() {
  int y = L.H - HEARD_FOOT_H;
  tft.fillRect(0, y, L.W, HEARD_FOOT_H, C_BG);
  tft.setTextDatum(ML_DATUM);
  int n = heardCopy();
  HeardRx* snap = heardSnap;
  HeardRx rb[RBN_HEARD_MAX];
  portENTER_CRITICAL(&heardMux);
  int nr = rbnHeardN;
  memcpy(rb, rbnHeard, nr * sizeof(HeardRx));
  portEXIT_CRITICAL(&heardMux);
  char line[120];
  double la, lo;
  bool me = gridToLatLon(myGrid, la, lo);
  int far = -1;
  double farKm = 0;
  for (int i = 0; i < n && me; i++) {
    if (isnan(snap[i].lat)) continue;
    double km = gcKm(la, lo, snap[i].lat, snap[i].lon);
    if (km > farKm) { farKm = km; far = i; }
  }
  if (far >= 0) {
    double d = S.miles ? farKm * 0.621371 : farKm;
    snprintf(line, sizeof line, "%d heard you   farthest %s %d %s (%d dB)", n, snap[far].call, (int)lround(d),
             S.miles ? "mi" : "km", snap[far].snr);
  } else {
    snprintf(line, sizeof line, "%s", heardStatus);
  }
  tft.setTextColor(n ? C_TEXT : C_DIM, C_BG);
  tft.drawString(fitText(line, L.W - 8, 1), 4, y + 8, 1);
  // second line: RBN skimmers that heard our CW, strongest first
  uint32_t now = millis();
  int o = 0;
  line[0] = 0;
  for (int k = 0; k < nr && o < 100; k++) {
    int best = -1;
    for (int j = 0; j < nr; j++)
      if (rb[j].hz && now - rb[j].ms < 1800000 && (best < 0 || rb[j].snr > rb[best].snr)) best = j;
    if (best < 0) break;
    o += snprintf(line + o, sizeof line - o, "%s%s %ddB", o ? "  " : "RBN: ", rb[best].call, rb[best].snr);
    rb[best].hz = 0;
  }
  if (!line[0]) snprintf(line, sizeof line, "%s", far >= 0 ? heardStatus : (S.cluster == 2 || S.cluster == 3 ?
                         "RBN: no skimmer has heard you yet" : "RBN: set Spot cluster to RBN to see CW skimmers"));
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString(fitText(line, L.W - 8, 1), 4, y + 21, 1);
}

// in portrait there is room under the map: the stations, farthest first
void drawHeardList() {
  Rect m = heardMapRect();
  int top = m.y + m.h + 6, bot = L.H - HEARD_FOOT_H - 2, rh = 12;
  if (bot - top < rh * 2) return;
  tft.fillRect(0, top - 2, L.W, bot - top + 2, C_BG);
  double la, lo;
  if (!gridToLatLon(myGrid, la, lo)) return;
  static float km[HEARD_MAX];
  int n = heardCopy();
  HeardRx* snap = heardSnap;
  for (int i = 0; i < n; i++) km[i] = isnan(snap[i].lat) ? -1 : gcKm(la, lo, snap[i].lat, snap[i].lon);
  int rows = (bot - top) / rh;
  tft.setTextDatum(TL_DATUM);
  for (int r = 0; r < rows; r++) {
    int best = -1;
    for (int j = 0; j < n; j++) if (km[j] >= 0 && (best < 0 || km[j] > km[best])) best = j;
    if (best < 0) break;
    char line[48];
    double d = S.miles ? km[best] * 0.621371 : km[best];
    snprintf(line, sizeof line, "%-10s %6d %s %4d dB %s", snap[best].call, (int)lround(d), S.miles ? "mi" : "km",
             snap[best].snr, snap[best].mode);
    tft.setTextColor(snrColor(snap[best].snr), C_BG);
    tft.drawString(line, 6, top + r * rh, 1);
    km[best] = -1;
  }
}

void drawHeard() {
  heardDirty = false;
  drawHeardMap();
  drawHeardList();
  drawHeardFooter();
}

void showHeard() {
  screen = SCR_HEARD;
  panelCtl = -1;
  tft.fillScreen(C_BG);
  drawTitleBar("Heard me", "Close", "Update");
  if (!heardAt) heardWant = true;              // first visit: ask right away
  drawHeard();
}

void onHeardPress(int x, int y) {
  if (y >= TITLE_H) return;
  if (x < 72) showMain();
  else if (x > L.W - 72) { heardWant = true; setHeardStatus("update requested"); drawHeardFooter(); }
}

