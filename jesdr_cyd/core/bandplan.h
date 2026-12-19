// Band plans, FT8 distance and bearing, spectrum extras (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Spectrum extras: peak hold, waterfall levels, band plan; FT8 distance and bearing
// ============================================================================
const uint8_t PEAK_S[] = {0, 1, 2, 3, 5};             // peak hold time, seconds (0 = off)
const int8_t WF_BLACK[] = {-6, -3, 0, 3, 6, 9};       // dB added to the waterfall's black point
const uint8_t WF_CONTRAST[] = {60, 45, 32, 22};       // dB from black to full color
const char* const WF_CON_NAME[] = {"Low", "Normal", "High", "Max"};

// Simplified IARU band plans: CW, narrow-band digital and phone/all-mode segments.
// A guide only: national rules come first. Frequencies in Hz.
enum { BP_NONE = 0, BP_CW, BP_DIG, BP_PH };
const BpSeg BP_R1[] = {
  {1810000, 1838000, BP_CW}, {1838000, 1843000, BP_DIG}, {1843000, 2000000, BP_PH},
  {3500000, 3570000, BP_CW}, {3570000, 3600000, BP_DIG}, {3600000, 3800000, BP_PH},
  {5351500, 5354000, BP_CW}, {5354000, 5366000, BP_PH}, {5366000, 5366500, BP_DIG},
  {7000000, 7040000, BP_CW}, {7040000, 7060000, BP_DIG}, {7060000, 7200000, BP_PH},
  {10100000, 10130000, BP_CW}, {10130000, 10150000, BP_DIG},
  {14000000, 14070000, BP_CW}, {14070000, 14112000, BP_DIG}, {14112000, 14350000, BP_PH},
  {18068000, 18095000, BP_CW}, {18095000, 18120000, BP_DIG}, {18120000, 18168000, BP_PH},
  {21000000, 21070000, BP_CW}, {21070000, 21151000, BP_DIG}, {21151000, 21450000, BP_PH},
  {24890000, 24915000, BP_CW}, {24915000, 24940000, BP_DIG}, {24940000, 24990000, BP_PH},
  {28000000, 28070000, BP_CW}, {28070000, 28320000, BP_DIG}, {28320000, 29700000, BP_PH},
  {50000000, 50100000, BP_CW}, {50100000, 50300000, BP_PH}, {50300000, 50400000, BP_DIG}, {50400000, 52000000, BP_PH},
  {0, 0, 0}};
const BpSeg BP_R2[] = {
  {1800000, 1840000, BP_CW}, {1840000, 1850000, BP_DIG}, {1850000, 2000000, BP_PH},
  {3500000, 3570000, BP_CW}, {3570000, 3600000, BP_DIG}, {3600000, 4000000, BP_PH},
  {5330500, 5406400, BP_PH},
  {7000000, 7040000, BP_CW}, {7040000, 7060000, BP_DIG}, {7060000, 7300000, BP_PH},
  {10100000, 10130000, BP_CW}, {10130000, 10150000, BP_DIG},
  {14000000, 14070000, BP_CW}, {14070000, 14112000, BP_DIG}, {14112000, 14350000, BP_PH},
  {18068000, 18095000, BP_CW}, {18095000, 18120000, BP_DIG}, {18120000, 18168000, BP_PH},
  {21000000, 21070000, BP_CW}, {21070000, 21150000, BP_DIG}, {21150000, 21450000, BP_PH},
  {24890000, 24915000, BP_CW}, {24915000, 24940000, BP_DIG}, {24940000, 24990000, BP_PH},
  {28000000, 28070000, BP_CW}, {28070000, 28300000, BP_DIG}, {28300000, 29700000, BP_PH},
  {50000000, 50100000, BP_CW}, {50100000, 50300000, BP_PH}, {50300000, 50400000, BP_DIG}, {50400000, 54000000, BP_PH},
  {0, 0, 0}};
const BpSeg BP_R3[] = {
  {1800000, 1830000, BP_CW}, {1830000, 1840000, BP_DIG}, {1840000, 2000000, BP_PH},
  {3500000, 3535000, BP_CW}, {3535000, 3900000, BP_PH},
  {7000000, 7030000, BP_CW}, {7030000, 7040000, BP_DIG}, {7040000, 7300000, BP_PH},
  {10100000, 10130000, BP_CW}, {10130000, 10150000, BP_DIG},
  {14000000, 14070000, BP_CW}, {14070000, 14112000, BP_DIG}, {14112000, 14350000, BP_PH},
  {18068000, 18095000, BP_CW}, {18095000, 18120000, BP_DIG}, {18120000, 18168000, BP_PH},
  {21000000, 21070000, BP_CW}, {21070000, 21150000, BP_DIG}, {21150000, 21450000, BP_PH},
  {24890000, 24915000, BP_CW}, {24915000, 24940000, BP_DIG}, {24940000, 24990000, BP_PH},
  {28000000, 28070000, BP_CW}, {28070000, 28300000, BP_DIG}, {28300000, 29700000, BP_PH},
  {50000000, 50100000, BP_CW}, {50100000, 50500000, BP_PH}, {50500000, 54000000, BP_PH},
  {0, 0, 0}};
// FT8 / FT4 dial frequencies; their signals sit 0..3 kHz above the dial (USB)
const uint32_t FT8_DIALS[] = {1840000, 3573000, 5357000, 7074000, 10136000, 14074000, 18100000, 21074000,
                              24915000, 28074000, 50313000};
const uint32_t FT4_DIALS[] = {3575000, 7047500, 10140000, 14080000, 18104000, 21140000, 24919000, 28180000, 50318000};

// Maidenhead locator -> latitude / longitude of the square's center (4 or 6 characters)
bool gridToLatLon(const char* g, double& lat, double& lon) {
  int n = strlen(g);
  if (n < 4) return false;
  char a = toupper(g[0]), b = toupper(g[1]);
  if (a < 'A' || a > 'R' || b < 'A' || b > 'R' || !isdigit(g[2]) || !isdigit(g[3])) return false;
  lon = (a - 'A') * 20.0 - 180.0 + (g[2] - '0') * 2.0;
  lat = (b - 'A') * 10.0 - 90.0 + (g[3] - '0') * 1.0;
  if (n >= 6 && isalpha(g[4]) && isalpha(g[5])) {
    lon += (toupper(g[4]) - 'A') * (2.0 / 24) + 1.0 / 24;
    lat += (toupper(g[5]) - 'A') * (1.0 / 24) + 0.5 / 24;
  } else {
    lon += 1.0;
    lat += 0.5;
  }
  return true;
}

// IARU region from our own grid: 1 Europe/Africa/Middle East/Russia, 2 Americas, 3 Asia-Pacific
int regionFromGrid(const char* g) {
  double lat, lon;
  if (!gridToLatLon(g, lat, lon)) return 2;
  if (lon < -25) return 2;
  if (lon < 60 || lat > 40) return 1;
  return 3;
}

int bandPlanRegion() {
  if (S.bandPlan == 0) return 0;
  if (S.bandPlan == 1) return regionFromGrid(myGrid);
  return S.bandPlan - 1;
}

uint8_t bandPlanKind(const BpSeg* t, double hz) {
  for (; t->hi; t++) if (hz >= t->lo && hz < t->hi) return t->kind;
  return BP_NONE;
}


// ---- FT8 list: remember each station's grid so later messages show distance too ----
struct GridMemo { char call[12]; char grid[5]; };
GridMemo gridMemo[48];
int gridMemoHead = 0;

bool isGrid4(const char* t) {
  return strlen(t) == 4 && t[0] >= 'A' && t[0] <= 'R' && t[1] >= 'A' && t[1] <= 'R' &&
         isdigit(t[2]) && isdigit(t[3]) && strcmp(t, "RR73");
}

int splitWords(const char* msg, char w[][14], int maxw) {
  int n = 0;
  const char* p = msg;
  while (*p && n < maxw) {
    while (*p == ' ') p++;
    if (!*p) break;
    int k = 0;
    while (*p && *p != ' ') { if (k < 13) w[n][k++] = *p; p++; }
    w[n][k] = 0;
    n++;
  }
  return n;
}

// sending station's call and (if the message carries one) its grid
void ft8Sender(const char* msg, char* call, char* grid) {
  char w[6][14];
  int n = splitWords(msg, w, 6);
  call[0] = grid[0] = 0;
  if (n < 2) return;
  bool cq = !strcmp(w[0], "CQ");
  if (isGrid4(w[n - 1])) {
    strcpy(grid, w[n - 1]);
    strncpy(call, w[n - 2], 11);
  } else {
    strncpy(call, cq ? w[n - 1] : w[1], 11);
  }
  call[11] = 0;
  char* lt = strchr(call, '<');                     // hashed calls: <K1ABC>
  if (lt) { memmove(call, lt + 1, strlen(lt)); char* gt = strchr(call, '>'); if (gt) *gt = 0; }
}

void ft8Learn(const char* msg) {
  char call[12], grid[5];
  ft8Sender(msg, call, grid);
  if (!call[0] || !grid[0]) return;
  for (auto& m : gridMemo) if (!strcmp(m.call, call)) { strcpy(m.grid, grid); return; }
  strcpy(gridMemo[gridMemoHead].call, call);
  strcpy(gridMemo[gridMemoHead].grid, grid);
  gridMemoHead = (gridMemoHead + 1) % 48;
}

// distance and bearing from our grid to the sender; false if either grid is unknown
bool ft8DistBearing(const char* msg, int& dist, int& brg) {
  double la1, lo1, la2, lo2;
  if (!gridToLatLon(myGrid, la1, lo1)) return false;
  char call[12], grid[5];
  ft8Sender(msg, call, grid);
  if (!grid[0]) {
    if (!call[0]) return false;
    for (auto& m : gridMemo) if (!strcmp(m.call, call)) { strcpy(grid, m.grid); break; }
    if (!grid[0]) return false;
  }
  if (!gridToLatLon(grid, la2, lo2)) return false;
  const double R = 6371.0, d2r = M_PI / 180.0;
  double p1 = la1 * d2r, p2 = la2 * d2r, dl = (lo2 - lo1) * d2r;
  double a = sin((p2 - p1) / 2) * sin((p2 - p1) / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
  double km = 2 * R * atan2(sqrt(a), sqrt(1 - a));
  double b = atan2(sin(dl) * cos(p2), cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl)) / d2r;
  dist = (int)lround(S.miles ? km * 0.621371 : km);
  brg = ((int)lround(b) + 360) % 360;
  return true;
}
