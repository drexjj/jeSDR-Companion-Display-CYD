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
// decodes from its WSJT-X UDP. (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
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
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 10, filled ? col : PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 10, col);
  tft.setFont(&fonts::FreeSansBold12pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(filled ? BG : col, filled ? col : PANEL);
  tft.drawString(cap, r.x + r.w / 2, r.y + r.h / 2);
}
void dgBox(const R& r, const char* title) {
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 10, PANEL);
  if (!title) return;
  tft.setFont(&fonts::FreeSans9pt7b);
  tft.setTextDatum(top_right);
  tft.setTextColor(DIM, PANEL);
  tft.drawString(title, r.x + r.w - 12, r.y + 6);
}
// text clipped to w pixels in the current font
void dgClipDraw(const char* s, int x, int y, int w) {
  char b[160];
  strlcpy(b, s, sizeof b);
  int n = strlen(b);
  while (n > 0 && tft.textWidth(b) > w) b[--n] = 0;
  tft.drawString(b, x, y);
}
// the panel's note line, or the link's state, at the bottom right of a box
const char* dgStatus() {
  if (dgMsg[0] && millis() - dgMsgAt < 6000) return dgMsg;
  dgMsg[0] = 0;
  if (!dgLinked) return logDownAt ? "can't reach jeSDR's web interface" : "connecting to jeSDR...";
  return "";
}

// =============================== FT8 / FT4 / FT2 ===============================
const R FT_LIST = {8, DG_Y + 4, 836, DG_H - 8};
const R FT_QSO = {852, DG_Y + 4, W - 860, 112};
R ftBtn(int i) {                                 // CQ ANSWER / LOG HALT, two by two
  int w = (FT_QSO.w - 10) / 2, h = (DG_H - FT_QSO.h - 24) / 2;
  return {FT_QSO.x + (i % 2) * (w + 10), FT_QSO.y + FT_QSO.h + 8 + (i / 2) * (h + 8), w, h};
}
int ftRows() { return (FT_LIST.h - 30) / DG_ROW; }
int ftRowIdx(int r) { return (ft8Head - 1 - r + 2 * FT8_MAX) % FT8_MAX; }

void drawFtList() {
  dgBox(FT_LIST, nullptr);
  tft.setFont(&fonts::FreeMono12pt7b);           // the header lines up with the columns
  tft.setTextDatum(top_left);
  tft.setTextColor(DIM, PANEL);
  char h[64];
  snprintf(h, sizeof h, "UTC     dB   DT Freq  %s band activity (%d)", wsjtMode[0] ? wsjtMode : curMode(), ft8Count);
  tft.drawString(h, FT_LIST.x + 12, FT_LIST.y + 4);
  int n = min(ft8Count, ftRows());
  for (int r = 0; r < n; r++) {
    int idx = ftRowIdx(r);
    const Ft8Decode& d = ft8[idx];
    int y = FT_LIST.y + 28 + r * DG_ROW;
    bool sel = idx == dgPick;
    char wc[12], wg[5];
    ft8Sender(d.msg, wc, wg);
    bool toMe = myCall[0] && !strncasecmp(d.msg, myCall, strlen(myCall)) && d.msg[strlen(myCall)] == ' ';
    bool cq = !strncmp(d.msg, "CQ ", 3);
    uint16_t bg = sel ? EDGE : (toMe ? (nightT5 ? 0x2000 : 0x4100) : PANEL);
    if (bg != PANEL) tft.fillRect(FT_LIST.x + 4, y - 1, FT_LIST.w - 8, DG_ROW, bg);
    uint32_t s = d.ms / 1000;
    char line[80];
    snprintf(line, sizeof line, "%02lu%02lu%02lu %3d %4.1f %4u  %s", (unsigned long)(s / 3600 % 24),
             (unsigned long)(s / 60 % 60), (unsigned long)(s % 60), d.snr, d.dt10 / 10.0f, d.df, d.msg);
    tft.setFont(&fonts::FreeMono12pt7b);
    tft.setTextDatum(top_left);
    tft.setTextColor(toMe ? AMBER : (cq ? GREEN : (d.lowConf ? DIM : TEXT)), bg);
    dgClipDraw(line, FT_LIST.x + 12, y, FT_LIST.w - 150);
    if (wc[0] && strcasecmp(wc, myCall)) drawWorkedMark(wc, FT_LIST.x + FT_LIST.w - 12, y + DG_ROW / 2 - 1, bg);
  }
  if (!ft8Count) {
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(DIM, PANEL);
    tft.drawString("Decodes appear here each slot (jeSDR's WSJTX_UDP)", FT_LIST.x + FT_LIST.w / 2, FT_LIST.y + FT_LIST.h / 2);
  }
}

void drawFtQso() {
  dgBox(FT_QSO, "QSO");
  const int x = FT_QSO.x + 14;
  tft.setTextDatum(top_left);
  // the station: jeSDR's DX call, else the decode picked
  char dx[16] = "", grid[8] = "";
  if (dgPick >= 0) { ft8Sender(ft8[dgPick].msg, dx, grid); }
  else if (ft8St.dx[0]) { strlcpy(dx, ft8St.dx, sizeof dx); strlcpy(grid, ft8St.dxgrid, sizeof grid); }
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextColor(dx[0] ? TEXT : DIM, PANEL);
  int w = tft.drawString(dx[0] ? dx : "no station", x, FT_QSO.y + 8);
  if (grid[0]) {
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(ACCENT, PANEL);
    tft.drawString(grid, x + w + 12, FT_QSO.y + 14);
  }
  // the transmitter
  bool on = ft8St.busy || rig.ptt;
  char t[64];
  if (on) snprintf(t, sizeof t, "TX  %s", ft8St.cur);
  else if (ft8St.txen) snprintf(t, sizeof t, "next: %s", ft8St.cur[0] ? ft8St.cur : "(enabled)");
  else snprintf(t, sizeof t, "TX off");
  tft.setFont(&fonts::FreeMonoBold12pt7b);
  tft.setTextColor(on ? RED : (ft8St.txen ? AMBER : DIM), PANEL);
  dgClipDraw(t, x, FT_QSO.y + 50, FT_QSO.w - 28);
  const char* st = dgStatus();
  if (!st[0] && ft8St.note[0] && millis() - ft8St.noteAt < 30000) st = ft8St.note;
  tft.setFont(&fonts::FreeSans9pt7b);
  tft.setTextColor(AMBER, PANEL);
  dgClipDraw(st, x, FT_QSO.y + 84, FT_QSO.w - 28);
  dgBtn(ftBtn(0), "CQ", GREEN);
  dgBtn(ftBtn(1), "ANSWER", dgPick >= 0 ? ACCENT : EDGE);
  dgBtn(ftBtn(2), "LOG", dgPick >= 0 || ft8St.dx[0] ? ACCENT : EDGE);
  dgBtn(ftBtn(3), "HALT", RED, ft8St.txen || ft8St.busy);
}

void ftPress(int x, int y) {
  char why[48];
  if (inR(ftBtn(0), x, y)) {
    if (!txAllowed(why, sizeof why)) dgNote(why);
    else { macroCommand("ft8 cq", "CQ"); dgNote("CQ: calling in the next slot"); }
  } else if (inR(ftBtn(1), x, y)) {
    if (dgPick < 0) { dgNote("tap a decode first"); }
    else if (!txAllowed(why, sizeof why)) dgNote(why);
    else { char t[64]; snprintf(t, sizeof t, "answering %.40s", ft8[dgPick].msg); sendWsjtReply(ft8[dgPick]); dgNote(t); dgPick = -1; }
  } else if (inR(ftBtn(2), x, y)) {
    if (dgPick >= 0) { Ft8Decode d = ft8[dgPick]; dgPick = -1; showLogFromDecode(d); return; }
    if (ft8St.dx[0]) { showLogForm(ft8St.dx); strlcpy(lf.grid, ft8St.dxgrid, sizeof lf.grid); drawLogFormT5(); return; }
    dgNote("tap a decode first");
  } else if (inR(ftBtn(3), x, y)) { macroCommand("ft8 halt", "HALT"); dgNote("HALT sent"); }
  else if (inR(FT_LIST, x, y)) {
    int r = (y - FT_LIST.y - 28) / DG_ROW;
    if (r >= 0 && r < min(ft8Count, ftRows())) { int idx = ftRowIdx(r); dgPick = dgPick == idx ? -1 : idx; }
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
  tft.setFont(&fonts::FreeMono12pt7b);
  int cw = max(1, (int)tft.textWidth("M"));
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
  tft.setTextDatum(top_left);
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
      tft.setTextColor(tx ? AMBER : TEXT, PANEL);
      x += tft.drawString(run, x, y);
    }
  }
}

void drawJttyLines(const R& r, int lines) {
  tft.setFont(&fonts::FreeMono12pt7b);
  tft.setTextDatum(top_left);
  int first = max(0, jtN - lines);
  for (int i = first; i < jtN; i++) {
    const JtLine& l = jtLines[i];
    int y = r.y + 8 + (i - first) * DG_ROW;
    char hz[12];
    snprintf(hz, sizeof hz, "%4d", l.hz);
    tft.setTextColor(DIM, PANEL);
    int w = tft.drawString(hz, r.x + 12, y);
    tft.setTextColor(l.tx ? AMBER : (l.done ? TEXT : ACCENT), PANEL);
    dgClipDraw(l.text, r.x + 12 + w + 16, y, r.w - w - 44);
  }
}

void drawTypedLine(const R& r, const char* hint) {
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 10, PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 10, dgTyped.length() ? GREEN : EDGE);
  tft.setFont(&fonts::FreeMono12pt7b);
  tft.setTextDatum(middle_left);
  if (dgTyped.length()) {
    tft.setTextColor(TEXT, PANEL);
    String t = dgTyped + "_";
    while (t.length() > 1 && tft.textWidth(t.c_str()) > r.w - 28) t.remove(0, 1);   // the end shows
    tft.drawString(t.c_str(), r.x + 14, r.y + r.h / 2);
  } else {
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(DIM, PANEL);
    tft.drawString(hint, r.x + 14, r.y + r.h / 2);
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
  tft.setFont(&fonts::FreeSans9pt7b);
  tft.setTextDatum(top_right);
  tft.setTextColor(st.busy || rig.ptt ? RED : DIM, PANEL);
  tft.drawString(s, TT_RX.x + TT_RX.w - 12, TT_RX.y + 6);
  const char* ds = dgStatus();
  if (ds[0]) { tft.setTextDatum(bottom_right); tft.setTextColor(AMBER, PANEL); tft.drawString(ds, TT_RX.x + TT_RX.w - 12, TT_RX.y + TT_RX.h - 6); }
  if (!dgStream().n && !dgIsJtty() && dgLinked) {
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(DIM, PANEL);
    tft.drawString("Received text appears here", TT_RX.x + TT_RX.w / 2, TT_RX.y + TT_RX.h / 2);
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
  tft.setFont(&fonts::FreeMono12pt7b);
  tft.setTextDatum(top_left);
  for (int r = 0; r < min(n, rows); r++) {
    const Js8Band& b = jsBand[order[r]];
    char h[24];
    snprintf(h, sizeof h, "%4d %3d", b.off, b.snr);
    int y = JS_BAND.y + 28 + r * DG_ROW;
    tft.setTextColor(DIM, PANEL);
    int w = tft.drawString(h, JS_BAND.x + 12, y);
    tft.setTextColor(b.done ? TEXT : ACCENT, PANEL);
    dgClipDraw(b.text, JS_BAND.x + 12 + w + 14, y, JS_BAND.w - w - 40);
  }
  // messages: the newest at the bottom
  int mrows = (JS_MSG.h - 30) / DG_ROW;
  for (int i = max(0, jsMsgN - mrows), r = 0; i < jsMsgN; i++, r++) {
    const Js8Msg& m = jsMsg[i];
    char t[200];
    snprintf(t, sizeof t, "%s: %s %s", m.from, m.to, m.text);
    tft.setTextColor(m.tx ? AMBER : (m.me ? GREEN : TEXT), PANEL);
    dgClipDraw(t, JS_MSG.x + 12, JS_MSG.y + 28 + r * DG_ROW, JS_MSG.w - 24);
  }
  const char* ds = dgStatus();
  if (!ds[0] && js8Note[0]) ds = js8Note;
  if (ds[0]) {
    tft.setFont(&fonts::FreeSans9pt7b);
    tft.setTextDatum(top_left);
    tft.setTextColor(AMBER, PANEL);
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
  if (!force && mode == dgShownMode && dgGen == dgShownGen && (!ftx || ft8g == dgShownFt8)) {
    static uint32_t tick = 0;                     // the notes expire; the link state changes
    if (millis() - tick < 1000) return;
    tick = millis();
  }
  if (ftx && workedDirty) workedDirty = false;
  dgShownMode = mode; dgShownGen = dgGen; dgShownFt8 = ft8g;
  if (ftx && ft8Dirty) ft8Dirty = false;
  tft.startWrite();
  tft.fillRect(0, DG_Y, W, DG_H, BG);
  if (ftx) { drawFtList(); drawFtQso(); }
  else if (dgIsJs8()) drawJs8Panel();
  else drawTextPanel();
  tft.endWrite();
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
  char t[48];
  snprintf(t, sizeof t, "offset %d Hz", off);
  dgNote(t);
  if (isFtxMode()) ft8St.txhz = off;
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
