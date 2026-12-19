// Spot list screen (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Spot list: every current spot near the band, tap one to tune (and set its mode)
// ============================================================================
const int SPL_BOT_H = 34, SPL_ROW_H = 20;
int splPage = 0;
bool splByAge = false;
uint32_t splGen = 0, splDrawn = 0;
Spot* const splRows = spotScratch;          // shared with the spectrum labels
int splN = 0;

int splPerPage() { return max(1, (L.H - TITLE_H - SPL_BOT_H - 6) / SPL_ROW_H); }

Rect splBtn(int k) {                          // prev, next
  int w = L.portrait ? 56 : 70;
  Rect r = {(int16_t)(k ? L.W - w - 2 : 2), (int16_t)(L.H - SPL_BOT_H), (int16_t)w, (int16_t)(SPL_BOT_H - 2)};
  return r;
}

uint16_t spotColor(uint8_t src) {
  return th(src == SP_POTA ? rgb(90, 225, 125) : (src == SP_CLUSTER ? rgb(110, 205, 255) : rgb(200, 205, 215)));
}

void drawSpotList() {
  splDrawn = millis();
  splGen = spotGen;
  splN = spotSnapshot(splRows);
  for (int i = 1; i < splN; i++) {            // sort: by frequency, or newest first
    Spot t = splRows[i];
    int j = i - 1;
    while (j >= 0 && (splByAge ? splRows[j].ms < t.ms : splRows[j].hz > t.hz)) { splRows[j + 1] = splRows[j]; j--; }
    splRows[j + 1] = t;
  }
  int per = splPerPage(), pages = max(1, (splN + per - 1) / per);
  if (splPage >= pages) splPage = pages - 1;
  tft.fillScreen(C_BG);
  drawTitleBar("Spots", "Close", splByAge ? "By freq" : "Newest");
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  tft.drawString(fitText(splByAge ? "newest first" : "by frequency", L.W - 150, 1), L.W / 2, 27, 1);
  int top = TITLE_H + 4;
  if (!splN) {
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(!S.pota && !S.cluster ? "Spots are off: SETUP > POTA spots / Spot cluster"
                                         : "No spots near this band yet", L.W / 2, (top + L.H - SPL_BOT_H) / 2, 1);
  }
  uint32_t now = millis();
  bool wide = L.W >= 300;
  for (int r = 0; r < per; r++) {
    int i = splPage * per + r;
    if (i >= splN) break;
    const Spot& sp = splRows[i];
    int y = top + r * SPL_ROW_H;
    if (r & 1) tft.fillRect(0, y, L.W, SPL_ROW_H, C_PANEL);
    uint16_t bg = (r & 1) ? C_PANEL : C_BG;
    int cy = y + SPL_ROW_H / 2;
    char f[16];
    snprintf(f, sizeof f, "%lu.%lu", (unsigned long)(sp.hz / 1000), (unsigned long)(sp.hz % 1000 / 100));
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(sp.hz == rig.freq ? C_GREEN : C_TEXT, bg);
    tft.drawString(f, 4, cy, 2);
    tft.setTextColor(spotColor(sp.src), bg);
    tft.drawString(sp.call, wide ? 76 : 66, cy, 2);
    char extra[24];
    bool dup = sp.mode[0] && !strncasecmp(sp.info, sp.mode, strlen(sp.mode));   // "FT8 -12dB" already says FT8
    if (dup) snprintf(extra, sizeof extra, "%s", sp.info);
    else snprintf(extra, sizeof extra, "%s%s%s", sp.mode, sp.mode[0] && sp.info[0] ? " " : "", sp.info);
    int ex = wide ? 170 : 150;
    char age[8];
    uint32_t mins = (now - sp.ms) / 60000;
    snprintf(age, sizeof age, "%lum", (unsigned long)mins);
    int aw = textW(tft, age, 1) + 6;
    tft.setTextColor(sp.txHz ? C_AMBER : C_DIM, bg);        // amber: tapping sets split
    tft.drawString(fitText(extra, L.W - ex - aw - 4, 1), ex, cy, 1);
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(C_DIM, bg);
    tft.drawString(age, L.W - 4, cy, 1);
  }
  for (int k = 0; k < 2; k++) {
    Rect b = splBtn(k);
    bool en = k ? splPage < pages - 1 : splPage > 0;
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 5, C_PANEL);
    tft.drawRoundRect(b.x, b.y, b.w, b.h, 5, en ? C_ACCENT : C_GRID);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(en ? C_ACCENT : C_EDGE, C_PANEL);
    tft.drawString(k ? "NEXT" : "PREV", b.x + b.w / 2, b.y + b.h / 2, 2);
  }
  char t[48];
  snprintf(t, sizeof t, "%d spots   page %d/%d", splN, splPage + 1, pages);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString(t, L.W / 2, L.H - SPL_BOT_H / 2 - 1, 1);
}

void showSpotList() {
  screen = SCR_SPOTS;
  panelCtl = -1;
  splPage = 0;
  drawSpotList();
}

// jeSDR mode for a spot's mode text, or nullptr to leave the mode alone
const char* spotModeFor(const Spot& sp) {
  const char* m = sp.mode;
  if (!strcasecmp(m, "CW")) return "CW";
  if (!strcasecmp(m, "SSB") || !strcasecmp(m, "USB") || !strcasecmp(m, "LSB")) return sp.hz < 10000000 ? "LSB" : "USB";
  if (!strcasecmp(m, "FT8")) return "FT8";
  if (!strcasecmp(m, "FT4")) return "FT4";
  if (!strcasecmp(m, "AM")) return "AM";
  return nullptr;
}

void onSpotListPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) showMain();
    else if (x > L.W - 72) { splByAge = !splByAge; splPage = 0; drawSpotList(); }
    return;
  }
  for (int k = 0; k < 2; k++) {
    if (!inRect(x, y, splBtn(k))) continue;
    int per = splPerPage(), pages = max(1, (splN + per - 1) / per);
    if (k && splPage < pages - 1) splPage++;
    if (!k && splPage > 0) splPage--;
    drawSpotList();
    return;
  }
  int r = (y - TITLE_H - 4) / SPL_ROW_H, i = splPage * splPerPage() + r;
  if (r < 0 || r >= splPerPage() || i >= splN || locked) return;
  const Spot& sp = splRows[i];
  tuneToSpot(sp.hz, sp.txHz);
  const char* m = spotModeFor(sp);
  if (m && strcmp(m, curMode())) setMode(m);
  showMain();
}
