// M5Stack Tab5 main screen in the digital modes: the waterfall shrinks to a strip along the top
// of the scope area and the rest becomes the mode's own panels, like a digital-mode program's.
//
// FT8 / FT4 / FT2: band activity (the decodes, newest on top, with NEW / NEW BAND / WKD marks)
//   and a QSO box: the station being worked, what jeSDR's transmitter is sending, and CQ,
//   ANSWER, LOG and HALT.
// RTTY / PSK: the received text (what was sent in amber), a line to type into with SEND, STOP
//   and CLEAR, and the eight RTTY/PSK macros.
// JTTY: the same, with one line per signal and its audio offset.
// JS8: band activity (offset, SNR, text) and the messages, with a line to type into, SEND and HALT.
// Tap the waterfall strip to move the transmit (and RTTY/PSK receive) offset there.
// The text and the transmitter's state come from jeSDR's WebSocket (core/jlog.h), the FT8
// decodes from its WSJT-X UDP. The panels are drawn off screen and pushed in one piece, only when
// something changed, so they don't flicker. (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
lgfx::LovyanGFX* G = &tft;                       // where the panels draw: the canvas, or the screen
M5Canvas dgc(&tft);                              // the screen's top down to the panels' bottom
bool dgcOk = false, dgcTried = false;
const int DG_Y = SC_Y + DG_WF_H, DG_H = SC_H - DG_WF_H;
const int DG_ROW = 25;                           // a text line (FreeMono12pt7b)
String dgTyped;                                  // the line being typed (RTTY, PSK, JTTY, JS8)
int dgPick = -1;                                 // the FT8 decode picked (ring index)
char dgMsg[72] = "";                             // a note on the panel, for 6 s
uint32_t dgMsgAt = 0;
uint32_t dgShownGen = 0xFFFFFFFF, dgShownFt8 = 0xFFFFFFFF;
int dgShownMode = -1;

bool digiLayout() { return isFtxMode() || isDigiTextMode(); }
bool dgIsJs8() { return !strcmp(curMode(), "JS8"); }
bool dgIsJtty() { return !strcmp(curMode(), "JTTY"); }
DgStream& dgStream() { return !strcmp(curMode(), "PSK") ? dgPsk : dgRtty; }

void dgNote(const char* t) { strlcpy(dgMsg, t, sizeof dgMsg); dgMsgAt = millis(); dgShownGen = 0xFFFFFFFF; }

// ---- small drawing helpers ----
void dgBtn(const R& r, const char* cap, uint16_t col, bool filled = false) {
  G->fillRoundRect(r.x, r.y, r.w, r.h, 10, filled ? col : PANEL);
  G->drawRoundRect(r.x, r.y, r.w, r.h, 10, col);
  G->setFont(&fonts::FreeSansBold12pt7b);
  G->setTextDatum(middle_center);
  G->setTextColor(filled ? BG : col, filled ? col : PANEL);
  G->drawString(cap, r.x + r.w / 2, r.y + r.h / 2);
}
void dgBox(const R& r, const char* title) {
  G->fillRoundRect(r.x, r.y, r.w, r.h, 10, PANEL);
  if (!title) return;
  G->setFont(&fonts::FreeSans9pt7b);
  G->setTextDatum(top_right);
  G->setTextColor(DIM, PANEL);
  G->drawString(title, r.x + r.w - 12, r.y + 6);
}
// text clipped to w pixels in the current font
void dgClipDraw(const char* s, int x, int y, int w) {
  char b[160];
  strlcpy(b, s, sizeof b);
  int n = strlen(b);
  while (n > 0 && G->textWidth(b) > w) b[--n] = 0;
  G->drawString(b, x, y);
}
// the panel's note line, or the link's state, at the bottom right of a box
const char* dgStatus() {
  if (dgMsg[0] && millis() - dgMsgAt < 6000) return dgMsg;
  dgMsg[0] = 0;
  if (!dgLinked) return logDownAt ? "can't reach jeSDR's web interface" : "connecting to jeSDR...";
  return "";
}

// =============================== FT8 / FT4 / FT2 ===============================
// No waterfall. On top, the slot map: the passband (200 to 2900 Hz) in channels one signal wide,
//   a row for the EVEN slots and one for the ODD: grey where a station was decoded in the last
//   minute, dark where it's open, amber where you transmit. Tap an open channel to transmit there
//   (in that row's slots).
// Left: the decodes, newest on top: slot (E/O), SNR, offset, message, country, distance, and the
//   worked-before mark. The switch in its header shows only CQs (and calls to you).
// Right: the slot clock and your TX slot; the station picked (grid, country, distance) and what
//   the transmitter is doing; CQ, ANSWER, LOG, HALT.
const int MAP_Y = TOP_H + STAT_H;               // the slot map takes the meter row too: taller rows
const R FT_MAP = {8, MAP_Y + 2, W - 16, DG_Y - MAP_Y - 6};
const int MAP_LBL = 64, MAP_TOP = 18;            // the row labels' width, the Hz scale's height
const int FT_LO = 200, FT_HI = 2900;
const int FTX_BOT = H - TILE_H;                  // FTx reaches down to the tiles (no button row)
const R FT_LIST = {8, DG_Y + 4, 836, FTX_BOT - DG_Y - 8};
const int FC_X = 852, FC_W = W - 860;            // the control column
const R FT_CLOCK = {FC_X, DG_Y + 4, FC_W, 40};
const R FT_QSO = {FC_X, FT_CLOCK.y + FT_CLOCK.h + 4, FC_W, 70};
R ftBtn(int i) {                                 // CQ ANSWER / LOG HALT, two by two
  int y0 = FT_QSO.y + FT_QSO.h + 6, h = (FTX_BOT - 4 - y0 - 6) / 2, w = (FC_W - 6) / 2;
  return {FC_X + (i % 2) * (w + 6), y0 + (i / 2) * (h + 6), w, h};
}
bool ftCqOnly = false;                           // the list's "CQ only" switch
R ftCqSw() { return {FT_LIST.x + FT_LIST.w - 150, FT_LIST.y + 3, 140, 24}; }

uint32_t ftSlotMs() { const char* m = curMode(); return !strcmp(m, "FT4") ? 7500 : (!strcmp(m, "FT2") ? 3750 : 15000); }
int ftChHz() { const char* m = curMode(); return !strcmp(m, "FT4") ? 90 : (!strcmp(m, "FT2") ? 150 : 50); }   // one signal
int ftChannels() { return (FT_HI - FT_LO) / ftChHz(); }
bool ftOddSlot(uint32_t msOfDay) { return (msOfDay / ftSlotMs()) & 1; }
uint32_t ftMsOfDay() { struct timeval tv; gettimeofday(&tv, nullptr); return (uint32_t)((tv.tv_sec % 86400) * 1000 + tv.tv_usec / 1000); }
bool ftIsCq(const Ft8Decode& d) { return !strncmp(d.msg, "CQ ", 3); }
bool ftToMe(const Ft8Decode& d) { size_t n = strlen(myCall); return n && !strncasecmp(d.msg, myCall, n) && d.msg[n] == ' '; }

// the rows shown: ring indexes, newest first, CQs (and calls to you) only when the switch is on
int ftRowsShown(int* out, int max) {
  int n = 0;
  for (int k = 0; k < ft8Count && n < max; k++) {
    int idx = (ft8Head - 1 - k + 2 * FT8_MAX) % FT8_MAX;
    if (ftCqOnly && !ftIsCq(ft8[idx]) && !ftToMe(ft8[idx])) continue;
    out[n++] = idx;
  }
  return n;
}
int ftRows() { return min((FT_LIST.h - 30) / DG_ROW, 16); }

// which channels hold a station in each slot parity: decodes of the last minute (FT8; the last
// four slots in any mode). busy[parity][channel]
const int FT_CH_MAX = 60;
void ftBusy(bool busy[2][FT_CH_MAX]) {
  memset(busy, 0, sizeof(bool) * 2 * FT_CH_MAX);
  uint32_t now = ftMsOfDay(), keep = 4 * ftSlotMs();
  int ch = ftChHz(), n = ftChannels();
  for (int k = 0; k < ft8Count; k++) {
    const Ft8Decode& d = ft8[(ft8Head - 1 - k + 2 * FT8_MAX) % FT8_MAX];
    if ((now - d.ms + 86400000u) % 86400000u > keep) continue;
    // a signal covers df .. df + one channel: mark each channel it touches
    for (int c = (d.df - FT_LO) / ch; c <= (d.df + ch - 1 - FT_LO) / ch; c++)
      if (c >= 0 && c < n && c < FT_CH_MAX) busy[ftOddSlot(d.ms)][c] = true;
  }
}
R ftCell(int odd, int c) {
  int n = ftChannels(), x0 = FT_MAP.x + MAP_LBL, w = FT_MAP.w - MAP_LBL;
  int rh = (FT_MAP.h - MAP_TOP - 4) / 2;
  int xa = x0 + c * w / n, xb = x0 + (c + 1) * w / n;
  return {xa, FT_MAP.y + MAP_TOP + odd * (rh + 4), xb - xa - 2, rh};
}
int ftMyCh() { return ft8St.txhz >= FT_LO ? (ft8St.txhz - FT_LO) / ftChHz() : -1; }

void drawFtMap() {
  G->fillRect(0, MAP_Y, W, DG_Y - MAP_Y, BG);
  bool busy[2][FT_CH_MAX];
  ftBusy(busy);
  int n = min(ftChannels(), FT_CH_MAX), mine = ftMyCh();
  G->setFont(&fonts::FreeSans9pt7b);             // the Hz scale
  G->setTextDatum(top_center);
  G->setTextColor(DIM, BG);
  for (int hz = 500; hz < FT_HI; hz += 500) {
    int c = (hz - FT_LO) / ftChHz();
    R r = ftCell(0, c);
    G->drawString(String(hz).c_str(), r.x, FT_MAP.y);
  }
  for (int odd = 0; odd < 2; odd++) {
    R r0 = ftCell(odd, 0);
    G->setFont(&fonts::FreeSansBold12pt7b);
    G->setTextDatum(middle_left);
    G->setTextColor(odd ? AMBER : ACCENT, BG);
    G->drawString(odd ? "ODD" : "EVEN", FT_MAP.x, r0.y + r0.h / 2);
    for (int c = 0; c < n; c++) {
      R r = ftCell(odd, c);
      bool me = c == mine && (bool)odd == ft8St.txodd;
      uint16_t fill = me ? AMBER : (busy[odd][c] ? DIM : PANEL);
      G->fillRect(r.x, r.y, r.w, r.h, fill);
      if (me && busy[odd][c]) G->drawRect(r.x, r.y, r.w, r.h, RED);   // yours, but someone's there
    }
  }
}

// country and distance for a call ("" when unknown)
void ftWhere(const char* msg, const char* call, char* cty, size_t cn, char* dist, size_t dn) {
  const FtCty* c = ftCtyFind(call);
  strlcpy(cty, c && c->cty[0] ? c->cty : "", cn);
  int d, brg;
  if (ft8DistBearing(msg, d, brg)) snprintf(dist, dn, "%d %s", d, S.miles ? "mi" : "km");
  else dist[0] = 0;
}

void drawFtList() {
  dgBox(FT_LIST, nullptr);
  G->setFont(&fonts::FreeSans9pt7b);
  G->setTextDatum(top_left);
  G->setTextColor(DIM, PANEL);
  char h[64];
  snprintf(h, sizeof h, "SLOT  dB   Hz   MESSAGE  (%s, %d)", wsjtMode[0] ? wsjtMode : curMode(), ft8Count);
  G->drawString(h, FT_LIST.x + 12, FT_LIST.y + 7);
  G->drawString("COUNTRY", FT_LIST.x + 470, FT_LIST.y + 7);
  R sw = ftCqSw();                                // the CQ-only switch
  G->fillRoundRect(sw.x, sw.y, sw.w, sw.h, 12, ftCqOnly ? GREEN : PANEL);
  G->drawRoundRect(sw.x, sw.y, sw.w, sw.h, 12, ftCqOnly ? GREEN : EDGE);
  G->setTextDatum(middle_center);
  G->setTextColor(ftCqOnly ? BG : DIM, ftCqOnly ? GREEN : PANEL);
  G->drawString(ftCqOnly ? "CQ ONLY" : "ALL CALLS", sw.x + sw.w / 2, sw.y + sw.h / 2);
  int idx[16];
  int n = ftRowsShown(idx, min(ftRows(), 16));
  for (int r = 0; r < n; r++) {
    const Ft8Decode& d = ft8[idx[r]];
    int y = FT_LIST.y + 30 + r * DG_ROW, cy = y + DG_ROW / 2;
    bool sel = idx[r] == dgPick, me = ftToMe(d), cq = ftIsCq(d);
    uint16_t bg = sel ? EDGE : (me ? (nightT5 ? 0x2000 : 0x4100) : PANEL);
    if (bg != PANEL) G->fillRect(FT_LIST.x + 4, y - 1, FT_LIST.w - 8, DG_ROW, bg);
    bool odd = ftOddSlot(d.ms);
    G->setFont(&fonts::FreeSansBold12pt7b);       // the slot: E blue, O amber
    G->setTextDatum(middle_left);
    G->setTextColor(odd ? AMBER : ACCENT, bg);
    G->drawString(odd ? "O" : "E", FT_LIST.x + 16, cy);
    char t[48];
    snprintf(t, sizeof t, "%3d %4u", d.snr, d.df);
    G->setFont(&fonts::FreeMono12pt7b);
    G->setTextColor(DIM, bg);
    G->drawString(t, FT_LIST.x + 44, cy);
    G->setTextColor(me ? AMBER : (cq ? GREEN : (d.lowConf ? DIM : TEXT)), bg);
    dgClipDraw(d.msg, FT_LIST.x + 160, cy, 300);
    char call[12], grid[5], cty[22], dist[16];
    ft8Sender(d.msg, call, grid);
    ftWhere(d.msg, call, cty, sizeof cty, dist, sizeof dist);
    const FtCty* c = ftCtyFind(call);
    G->setFont(&fonts::FreeSans12pt7b);           // the country: amber never worked, blue other band
    G->setTextColor(c && c->wb == 0 ? AMBER : (c && c->wb == 1 ? ACCENT : TEXT), bg);
    dgClipDraw(cty[0] ? cty : "--", FT_LIST.x + 470, cy, 190);
    G->setTextDatum(middle_right);
    G->setTextColor(DIM, bg);
    G->drawString(dist, FT_LIST.x + FT_LIST.w - 104, cy);
    if (call[0] && strcasecmp(call, myCall)) drawWorkedMark(call, FT_LIST.x + FT_LIST.w - 12, cy - 1, bg, G);
  }
  if (!n) {
    G->setFont(&fonts::FreeSans12pt7b);
    G->setTextDatum(middle_center);
    G->setTextColor(DIM, PANEL);
    G->drawString(ftCqOnly && ft8Count ? "No CQs yet (tap the switch for all calls)" : "Decodes appear here each slot (jeSDR's WSJTX_UDP)",
                  FT_LIST.x + FT_LIST.w / 2, FT_LIST.y + FT_LIST.h / 2 + 10);
  }
}

void drawFtControls() {
  // the slot clock, and where you transmit
  dgBox(FT_CLOCK, nullptr);
  uint32_t msDay = ftMsOfDay(), L = ftSlotMs();
  bool odd = ftOddSlot(msDay);
  char t[64];
  snprintf(t, sizeof t, "%s %2ds", odd ? "ODD" : "EVEN", (int)((L - msDay % L + 999) / 1000));
  G->setFont(&fonts::FreeSansBold12pt7b);
  G->setTextDatum(middle_left);
  G->setTextColor(odd ? AMBER : ACCENT, PANEL);
  G->drawString(t, FC_X + 12, FT_CLOCK.y + FT_CLOCK.h / 2 - 3);
  G->fillRect(FC_X + 12, FT_CLOCK.y + FT_CLOCK.h - 7, 140, 3, BG);
  G->fillRect(FC_X + 12, FT_CLOCK.y + FT_CLOCK.h - 7, max(2, (int)(140 * (msDay % L) / L)), 3, odd ? AMBER : ACCENT);
  snprintf(t, sizeof t, "TX %s  %d Hz", ft8St.txodd ? "ODD" : "EVEN", ft8St.txhz);
  G->setTextDatum(middle_right);
  G->setTextColor(AMBER, PANEL);
  G->drawString(t, FC_X + FC_W - 12, FT_CLOCK.y + FT_CLOCK.h / 2);
  // the station picked (or jeSDR's), and the transmitter
  dgBox(FT_QSO, nullptr);
  char dx[16] = "", grid[8] = "", msg[40] = "";
  if (dgPick >= 0) { ft8Sender(ft8[dgPick].msg, dx, grid); strlcpy(msg, ft8[dgPick].msg, sizeof msg); }
  else if (ft8St.dx[0]) { strlcpy(dx, ft8St.dx, sizeof dx); strlcpy(grid, ft8St.dxgrid, sizeof grid); snprintf(msg, sizeof msg, "X %s %s", dx, grid); }
  const int x = FC_X + 12;
  G->setTextDatum(top_left);
  G->setFont(&fonts::FreeSansBold12pt7b);
  G->setTextColor(dx[0] ? TEXT : DIM, PANEL);
  int w = G->drawString(dx[0] ? dx : "tap a station", x, FT_QSO.y + 6);
  if (dx[0]) {
    char cty[22], dist[16];
    ftWhere(msg, dx, cty, sizeof cty, dist, sizeof dist);
    snprintf(t, sizeof t, "%s  %s  %s", grid, cty, dist);
    G->setFont(&fonts::FreeSans9pt7b);
    G->setTextColor(ACCENT, PANEL);
    dgClipDraw(t, x + w + 10, FT_QSO.y + 10, FC_W - w - 34);
  }
  bool on = ft8St.busy || rig.ptt;
  if (on && rig.ptt && rig.watts >= 0) snprintf(t, sizeof t, "TX %.0fW %.1f:1 %s", rig.watts, rig.swr > 0 ? rig.swr : 1.0f, ft8St.cur);
  else if (on) snprintf(t, sizeof t, "TX  %s", ft8St.cur);
  else if (ft8St.txen) snprintf(t, sizeof t, "next: %s", ft8St.cur[0] ? ft8St.cur : "(enabled)");
  else {
    const char* st = dgStatus();
    if (!st[0] && ft8St.note[0] && millis() - ft8St.noteAt < 30000) st = ft8St.note;
    snprintf(t, sizeof t, "%s", st[0] ? st : "TX off");
  }
  G->setFont(&fonts::FreeMonoBold12pt7b);
  G->setTextColor(on ? RED : (ft8St.txen ? AMBER : DIM), PANEL);
  dgClipDraw(t, x, FT_QSO.y + 40, FC_W - 24);
  // the actions
  dgBtn(ftBtn(0), "CQ", GREEN);
  dgBtn(ftBtn(1), "ANSWER", dgPick >= 0 ? ACCENT : EDGE);
  dgBtn(ftBtn(2), "LOG", dgPick >= 0 || ft8St.dx[0] ? ACCENT : EDGE);
  dgBtn(ftBtn(3), "HALT", RED, ft8St.txen || ft8St.busy);
}

// a channel of the slot map: transmit there, in that row's slots
void ftPickChannel(int odd, int c) {
  int hz = FT_LO + c * ftChHz() + (ftChHz() - 50) / 2;   // the signal's lowest tone, centered in the channel
  char cmd[32];
  snprintf(cmd, sizeof cmd, "ft8 txhz %d", hz);
  if (!DEMO_MODE) consoleQueue(cmd);
  if ((bool)odd != ft8St.txodd && !DEMO_MODE) consoleQueue(odd ? "ft8 parity odd" : "ft8 parity even");
  ft8St.txhz = hz;
  ft8St.txodd = odd;
  bool busy[2][FT_CH_MAX];
  ftBusy(busy);
  char t[64];
  snprintf(t, sizeof t, busy[odd][c] ? "TX %s %d Hz: a station is there" : "TX %s %d Hz (open)", odd ? "ODD" : "EVEN", hz);
  dgNote(t);
}

void ftPress(int x, int y) {
  char why[48];
  if (y < DG_Y) {                                 // the slot map: a finger is wider than a channel,
    R e = ftCell(0, 0), o = ftCell(1, 0);         // so take the row it's nearest and the open channel
    int odd = y >= (e.y + e.h + o.y) / 2 ? 1 : 0; // nearest the finger (up to 4 channels away)
    int n = min(ftChannels(), FT_CH_MAX), c0 = -1;
    for (int c = 0; c < n; c++) { R r = ftCell(odd, c); if (x < r.x + r.w + 1) { c0 = c; break; } }
    if (c0 < 0) c0 = n - 1;
    if (x < FT_MAP.x + MAP_LBL) c0 = 0;
    bool busy[2][FT_CH_MAX];
    ftBusy(busy);
    int pick = c0;
    for (int d = 0; d <= 4; d++) {
      if (c0 - d >= 0 && !busy[odd][c0 - d]) { pick = c0 - d; break; }
      if (c0 + d < n && !busy[odd][c0 + d]) { pick = c0 + d; break; }
    }
    ftPickChannel(odd, pick);
    dgShownGen = 0xFFFFFFFF;
    return;
  }
  if (inR(ftBtn(0), x, y)) {
    if (!txAllowed(why, sizeof why)) dgNote(why);
    else { macroCommand("ft8 cq", "CQ"); dgNote("CQ: calling in the next slot"); }
  } else if (inR(ftBtn(1), x, y)) {
    if (dgPick < 0) { dgNote("tap a station in the list first"); }
    else if (!txAllowed(why, sizeof why)) dgNote(why);
    else { char t[64]; snprintf(t, sizeof t, "answering %.40s", ft8[dgPick].msg); sendWsjtReply(ft8[dgPick]); dgNote(t); dgPick = -1; }
  } else if (inR(ftBtn(2), x, y)) {
    if (dgPick >= 0) { Ft8Decode d = ft8[dgPick]; dgPick = -1; showLogFromDecode(d); return; }
    if (ft8St.dx[0]) { showLogForm(ft8St.dx); strlcpy(lf.grid, ft8St.dxgrid, sizeof lf.grid); drawLogFormT5(); return; }
    dgNote("tap a station in the list first");
  } else if (inR(ftBtn(3), x, y)) { macroCommand("ft8 halt", "HALT"); dgNote("HALT sent"); }
  else if (inR(ftCqSw(), x, y)) { ftCqOnly = !ftCqOnly; dgPick = -1; }
  else if (inR(FT_LIST, x, y)) {
    int r = (y - FT_LIST.y - 30) / DG_ROW, idx[16];
    int n = ftRowsShown(idx, min(ftRows(), 16));
    if (y >= FT_LIST.y + 30 && r >= 0 && r < n) dgPick = dgPick == idx[r] ? -1 : idx[r];
  } else return;
  dgShownGen = 0xFFFFFFFF;                        // redraw
}

// =============================== RTTY / PSK / JTTY ===============================
const int TX_H = 44, MAC_H = 42;
const R TT_RX = {8, DG_Y + 4, W - 16, DG_H - TX_H - MAC_H - 16};
const R TT_LINE = {8, DG_Y + 4 + TT_RX.h + 4, W - 16 - 3 * 112, TX_H};
R ttBtn(int i) { return {TT_LINE.x + TT_LINE.w + 8 + i * 112, TT_LINE.y, 104, TX_H}; }   // SEND STOP CLEAR
R macBtn(int i) {
  int w = (W - 16 - 7 * 8) / 8;
  return {8 + i * (w + 8), TT_LINE.y + TX_H + 4, w, MAC_H};
}

// the last lines of a character ring, wrapped at cols; tx marks per character
void drawTextRing(const DgStream& d, const R& r, int lines) {
  G->setFont(&fonts::FreeMono12pt7b);
  int cw = max(1, (int)G->textWidth("M"));
  int cols = (r.w - 24) / cw;
  if (cols > 120) cols = 120;
  // walk back from the end to find the start of the last `lines` wrapped lines
  uint32_t total = d.n, avail = min(total, (uint32_t)DG_TEXT);
  uint32_t start = total - avail;
  // break into lines from start
  static uint32_t ls[64];
  int nl = 0, col = 0;
  ls[nl++] = start;
  for (uint32_t i = start; i < total; i++) {
    char c = d.c[i % DG_TEXT];
    if (c == '\n' || col >= cols) {
      if (nl == 64) { memmove(ls, ls + 1, sizeof(uint32_t) * 63); nl--; }
      ls[nl++] = c == '\n' ? i + 1 : i;
      col = c == '\n' ? 0 : 1;
      continue;
    }
    col++;
  }
  int first = max(0, nl - lines);
  G->setTextDatum(top_left);
  for (int l = first; l < nl; l++) {
    uint32_t a = ls[l], b = l + 1 < nl ? ls[l + 1] : total;
    int y = r.y + 8 + (l - first) * DG_ROW, x = r.x + 12;
    for (uint32_t i = a; i < b; ) {                // runs of the same color
      bool tx = d.tx[i % DG_TEXT];
      char run[128];
      int k = 0;
      while (i < b && (bool)d.tx[i % DG_TEXT] == tx && k < 127) {
        char c = d.c[i % DG_TEXT];
        if (c != '\n') run[k++] = (c >= 32 && c < 127) ? c : ' ';
        i++;
      }
      run[k] = 0;
      G->setTextColor(tx ? AMBER : TEXT, PANEL);
      x += G->drawString(run, x, y);
    }
  }
}

void drawJttyLines(const R& r, int lines) {
  G->setFont(&fonts::FreeMono12pt7b);
  G->setTextDatum(top_left);
  int first = max(0, jtN - lines);
  for (int i = first; i < jtN; i++) {
    const JtLine& l = jtLines[i];
    int y = r.y + 8 + (i - first) * DG_ROW;
    char hz[12];
    snprintf(hz, sizeof hz, "%4d", l.hz);
    G->setTextColor(DIM, PANEL);
    int w = G->drawString(hz, r.x + 12, y);
    G->setTextColor(l.tx ? AMBER : (l.done ? TEXT : ACCENT), PANEL);
    dgClipDraw(l.text, r.x + 12 + w + 16, y, r.w - w - 44);
  }
}

void drawTypedLine(const R& r, const char* hint) {
  G->fillRoundRect(r.x, r.y, r.w, r.h, 10, PANEL);
  G->drawRoundRect(r.x, r.y, r.w, r.h, 10, dgTyped.length() ? GREEN : EDGE);
  G->setFont(&fonts::FreeMono12pt7b);
  G->setTextDatum(middle_left);
  if (dgTyped.length()) {
    G->setTextColor(TEXT, PANEL);
    String t = dgTyped + "_";
    while (t.length() > 1 && G->textWidth(t.c_str()) > r.w - 28) t.remove(0, 1);   // the end shows
    G->drawString(t.c_str(), r.x + 14, r.y + r.h / 2);
  } else {
    G->setFont(&fonts::FreeSans12pt7b);
    G->setTextColor(DIM, PANEL);
    G->drawString(hint, r.x + 14, r.y + r.h / 2);
  }
}

void drawTextPanel() {
  const char* m = curMode();
  dgBox(TT_RX, nullptr);
  int lines = (TT_RX.h - 12) / DG_ROW;
  if (dgIsJtty()) drawJttyLines(TT_RX, lines);
  else drawTextRing(dgStream(), TT_RX, lines);
  // the receiver / transmitter state, top right
  decltype(rttySt)& st = !strcmp(m, "PSK") ? pskSt : (dgIsJtty() ? jttySt : rttySt);
  char s[64];
  if (st.busy || rig.ptt) snprintf(s, sizeof s, "%s  TX%s", m, st.queued ? "  (more to send)" : "");
  else snprintf(s, sizeof s, "%s  RX%s", m, st.hz ? "" : "");
  if (st.hz) { char h[16]; snprintf(h, sizeof h, "  %d Hz", st.hz); strlcat(s, h, sizeof s); }
  G->setFont(&fonts::FreeSans9pt7b);
  G->setTextDatum(top_right);
  G->setTextColor(st.busy || rig.ptt ? RED : DIM, PANEL);
  G->drawString(s, TT_RX.x + TT_RX.w - 12, TT_RX.y + 6);
  const char* ds = dgStatus();
  if (ds[0]) { G->setTextDatum(bottom_right); G->setTextColor(AMBER, PANEL); G->drawString(ds, TT_RX.x + TT_RX.w - 12, TT_RX.y + TT_RX.h - 6); }
  if (!dgStream().n && !dgIsJtty() && dgLinked) {
    G->setFont(&fonts::FreeSans12pt7b);
    G->setTextDatum(middle_center);
    G->setTextColor(DIM, PANEL);
    G->drawString("Received text appears here", TT_RX.x + TT_RX.w / 2, TT_RX.y + TT_RX.h / 2);
  }
  drawTypedLine(TT_LINE, "Tap to type a message (or use a USB keyboard), then SEND");
  dgBtn(ttBtn(0), "SEND", dgTyped.length() ? GREEN : EDGE);
  dgBtn(ttBtn(1), "STOP", RED, st.busy);
  dgBtn(ttBtn(2), "CLEAR", DIM);
  for (int i = 0; i < 8; i++) {
    char label[24];
    const char* text;
    macroSplit(rtMacro[i], label, sizeof label, &text);
    R b = macBtn(i);
    dgBtn(b, rtMacro[i][0] ? label : "-", rtMacro[i][0] ? ACCENT : EDGE);
  }
}

void dgSendTyped() {
  if (!dgTyped.length()) return;
  String t = dgTyped;
  t.trim();
  if (!t.length()) return;
  macroSendText(t.c_str());                       // "<mode> send <text>", with the TX guards
  dgNote(macroStatus);
  if (!strncmp(macroStatus, "sent", 4) || !strncmp(macroStatus, "demo", 4)) dgTyped = "";
}

void textPress(int x, int y) {
  if (inR(TT_LINE, x, y)) { showKeys(KB_DGTX, (String(curMode()) + ": the message to send").c_str(), dgTyped); return; }
  if (inR(ttBtn(0), x, y)) dgSendTyped();
  else if (inR(ttBtn(1), x, y)) { macroStop(); dgNote("STOP sent"); }
  else if (inR(ttBtn(2), x, y)) {                // clear the typed line, or else the received text
    if (dgTyped.length()) dgTyped = "";
    else {
      char m[8], cmd[24];
      modeLower(m, sizeof m);
      snprintf(cmd, sizeof cmd, "%s clear", m);
      if (!DEMO_MODE) consoleQueue(cmd);
      if (dgIsJtty()) jtN = 0; else dgStream().n = 0;
    }
  } else {
    for (int i = 0; i < 8; i++) if (inR(macBtn(i), x, y)) { macroRun(i); dgNote(macroStatus); break; }
  }
  dgShownGen = 0xFFFFFFFF;
}

// =============================== JS8 ===============================
const R JS_BAND = {8, DG_Y + 4, 700, DG_H - TX_H - 16};
const R JS_MSG = {716, DG_Y + 4, W - 724, DG_H - TX_H - 16};
const R JS_LINE = {8, JS_BAND.y + JS_BAND.h + 4, W - 16 - 2 * 112, TX_H};
R jsBtn(int i) { return {JS_LINE.x + JS_LINE.w + 8 + i * 112, JS_LINE.y, 104, TX_H}; }   // SEND HALT

void drawJs8Panel() {
  dgBox(JS_BAND, "band activity");
  dgBox(JS_MSG, "messages");
  // band activity: the most recent first
  int order[JB_N], n = 0;
  for (int i = 0; i < JB_N; i++) if (jsBand[i].at) order[n++] = i;
  for (int a = 0; a < n; a++) for (int b = a + 1; b < n; b++) if (jsBand[order[b]].at > jsBand[order[a]].at) { int t = order[a]; order[a] = order[b]; order[b] = t; }
  int rows = (JS_BAND.h - 30) / DG_ROW;
  G->setFont(&fonts::FreeMono12pt7b);
  G->setTextDatum(top_left);
  for (int r = 0; r < min(n, rows); r++) {
    const Js8Band& b = jsBand[order[r]];
    char h[24];
    snprintf(h, sizeof h, "%4d %3d", b.off, b.snr);
    int y = JS_BAND.y + 28 + r * DG_ROW;
    G->setTextColor(DIM, PANEL);
    int w = G->drawString(h, JS_BAND.x + 12, y);
    G->setTextColor(b.done ? TEXT : ACCENT, PANEL);
    dgClipDraw(b.text, JS_BAND.x + 12 + w + 14, y, JS_BAND.w - w - 40);
  }
  // messages: the newest at the bottom
  int mrows = (JS_MSG.h - 30) / DG_ROW;
  for (int i = max(0, jsMsgN - mrows), r = 0; i < jsMsgN; i++, r++) {
    const Js8Msg& m = jsMsg[i];
    char t[200];
    snprintf(t, sizeof t, "%s: %s %s", m.from, m.to, m.text);
    G->setTextColor(m.tx ? AMBER : (m.me ? GREEN : TEXT), PANEL);
    dgClipDraw(t, JS_MSG.x + 12, JS_MSG.y + 28 + r * DG_ROW, JS_MSG.w - 24);
  }
  const char* ds = dgStatus();
  if (!ds[0] && js8Note[0]) ds = js8Note;
  if (ds[0]) {
    G->setFont(&fonts::FreeSans9pt7b);
    G->setTextDatum(top_left);
    G->setTextColor(AMBER, PANEL);
    dgClipDraw(ds, JS_MSG.x + 12, JS_MSG.y + 6, JS_MSG.w - 140);
  }
  drawTypedLine(JS_LINE, "Tap to type a message for JS8Call (e.g. W1ABC SNR?), then SEND");
  dgBtn(jsBtn(0), "SEND", dgTyped.length() ? GREEN : EDGE);
  dgBtn(jsBtn(1), "HALT", RED);
}

void js8Press(int x, int y) {
  if (inR(JS_LINE, x, y)) { showKeys(KB_DGTX, "JS8: the message to send", dgTyped); return; }
  if (inR(jsBtn(0), x, y)) dgSendTyped();
  else if (inR(jsBtn(1), x, y)) { macroStop(); dgNote("HALT sent"); }
  else if (inR(JS_MSG, x, y) || inR(JS_BAND, x, y)) return;
  dgShownGen = 0xFFFFFFFF;
}

// =============================== the panel ===============================
void digiPoll(bool force) {
  if (!digiLayout()) return;
  const char* cm = curMode();
  int mode = cm[0] * 961 + cm[1] * 31 + cm[2];
  uint32_t ft8g = ft8Head * 1000u + ft8Count + (workedDirty ? 7 : 0);
  bool ftx = isFtxMode();
  static char shownStatus[72] = "";
  static uint32_t lastDraw = 0;
  static uint32_t slotTick = 0;                   // the slot clock counts down each second
  if (ftx && millis() - slotTick >= 1000) { slotTick = millis(); force = true; }
  const char* st = dgStatus();
  bool changed = mode != dgShownMode || dgGen != dgShownGen || (ftx && ft8g != dgShownFt8) || strcmp(st, shownStatus);
  if (!force && !changed) return;                // nothing new: leave the screen alone
  if (!force && millis() - lastDraw < 150) return;   // at most one redraw per 150 ms
  lastDraw = millis();
  strlcpy(shownStatus, st, sizeof shownStatus);
  if (ftx && workedDirty) workedDirty = false;
  dgShownMode = mode; dgShownGen = dgGen; dgShownFt8 = ft8g;
  if (ftx && ft8Dirty) ft8Dirty = false;
  if (!dgcTried) {                                // off screen, in PSRAM
    dgcTried = true;
    dgc.setColorDepth(16);
    dgc.setPsram(true);
    dgcOk = dgc.createSprite(W, H - TILE_H);      // down to FTx's bottom (the others stop higher)
  }
  G = dgcOk ? (lgfx::LovyanGFX*)&dgc : (lgfx::LovyanGFX*)&tft;
  if (!dgcOk) tft.startWrite();
  G->fillRect(0, DG_Y, W, (ftx ? FTX_BOT : DG_Y + DG_H) - DG_Y, BG);
  if (ftx) { drawFtMap(); drawFtList(); drawFtControls(); }
  else if (dgIsJs8()) drawJs8Panel();
  else drawTextPanel();
  if (dgcOk) {                                    // one push: no half-drawn frame on the screen
    tft.startWrite();
    int top = ftx ? MAP_Y : DG_Y;                 // FTx: the slot map above the panels too
    tft.setClipRect(0, top, W, (ftx ? FTX_BOT : DG_Y + DG_H) - top);
    dgc.pushSprite(0, 0);
    tft.clearClipRect();
  }
  tft.endWrite();
  G = &tft;
}

void digiPress(int x, int y) {
  if (isFtxMode()) ftPress(x, y);
  else if (dgIsJs8()) js8Press(x, y);
  else textPress(x, y);
  if (page == PG_MAIN) digiPoll(true);
}

int digiTxHz() {                                 // the transmit offset jeSDR reported, 0 unknown
  if (isFtxMode()) return ft8St.txhz;
  if (!strcmp(curMode(), "PSK")) return pskSt.hz;
  if (dgIsJtty()) return jttySt.hz;
  if (!strcmp(curMode(), "RTTY")) return rttySt.hz;
  return 0;
}

// a tap on the waterfall strip: the transmit (and RTTY/PSK receive) audio offset goes there
void digiStripTap(int x) {
  int off = (int)lroundf((x - W / 2) * pxHz());
  if (!strcmp(curMode(), "LSB")) off = -off;
  if (off < 200 || off > 3000) { dgNote("tap inside the passband (200 to 3000 Hz above the dial)"); digiPoll(true); return; }
  char cmd[32], m[8];
  if (isFtxMode()) snprintf(cmd, sizeof cmd, "ft8 txhz %d", off);
  else if (dgIsJs8()) { dgNote("JS8: set the offset in JS8Call"); digiPoll(true); return; }
  else { modeLower(m, sizeof m); snprintf(cmd, sizeof cmd, "%s txhz %d", m, off); }
  if (!DEMO_MODE) consoleQueue(cmd);
  if (isFtxMode()) ft8St.txhz = off;
  char t[48];
  snprintf(t, sizeof t, "offset %d Hz", off);
  dgNote(t);
  digiPoll(true);
}

// the keyboard's OK sends the message (Back keeps it on the line, unsent)
void dgKbDone(bool ok, const String& t) {
  dgTyped = t;
  if (strcmp(curMode(), "PSK")) dgTyped.toUpperCase();
  if (ok) dgSendTyped();
  drawAll();
}

// the USB keyboard in a text mode: typing goes to the message line (app.h keyPress)
bool digiKey(uint16_t k, char ch, bool ctrl) {
  if (page != PG_MAIN || !isDigiTextMode() || ctrl) return false;
  if (k == 0x28 || k == 0x58) { dgSendTyped(); digiPoll(true); return true; }   // Enter
  if (k == 0x2A) { if (dgTyped.length()) dgTyped.remove(dgTyped.length() - 1); digiPoll(true); return true; }
  if (k == 0x29 && dgTyped.length()) { dgTyped = ""; digiPoll(true); return true; }   // Esc clears the line
  if (k >= 0x3A && k <= 0x41 && !dgIsJs8()) {     // F1..F8: the macros
    macroRun(k - 0x3A); dgNote(macroStatus); digiPoll(true); return true;
  }
  if (ch && dgTyped.length() < 200) {
    if (strcmp(curMode(), "PSK")) ch = toupper((unsigned char)ch);   // RTTY, JTTY and JS8 are upper case
    dgTyped += ch;
    digiPoll(true);
    return true;
  }
  return false;
}
}  // namespace t5
