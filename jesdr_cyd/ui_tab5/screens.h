// M5Stack Tab5 screen: the full-screen pages behind the control tiles: FT8/FT4 decodes,
// spots, macros, memory channels and solar conditions. Their data and sending live in the
// shared core. (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
const int BOT_Y = H - 96, BOT_H = 84;                 // the bottom button row of a page
R botBtn(int i, int n) { int w = (W - 32 - (n - 1) * 14) / n; return {16 + i * (w + 14), BOT_Y, w, BOT_H}; }
void drawBot(int i, int n, const char* cap, uint16_t col) {
  R r = botBtn(i, n);
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 14, PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 14, col);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(col, PANEL);
  tft.drawString(cap, r.x + r.w / 2, r.y + r.h / 2);
}
void drawStatusLine(const char* s, uint16_t col) {      // just above the bottom row
  tft.fillRect(0, BOT_Y - 40, W, 36, BG);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(col, BG);
  tft.drawString(s, W / 2, BOT_Y - 22);
}

// ---------------- FT8 / FT4 decodes ----------------
const int DEC_ROW_H = 46, DEC_ROWS = (BOT_Y - 44 - TITLE_H - 8) / DEC_ROW_H;
int decPick = -1;                                      // ring index of the selected decode
char decMsg[64] = "";

void drawDecodesT5() {
  page = PG_DEC;
  ft8Dirty = false;
  tft.startWrite();
  tft.fillScreen(BG);
  char t[40];
  snprintf(t, sizeof t, "%s decodes (%d)", wsjtMode[0] ? wsjtMode : "FT8", ft8Count);
  drawTitleSpk(t, "Clear");
  tft.setFont(&fonts::FreeMonoBold18pt7b);
  tft.setTextDatum(middle_left);
  int n = min(ft8Count, DEC_ROWS);
  for (int r = 0; r < n; r++) {
    int idx = (ft8Head - 1 - r + 2 * FT8_MAX) % FT8_MAX;
    const Ft8Decode& d = ft8[idx];
    int y = TITLE_H + 8 + r * DEC_ROW_H;
    bool sel = idx == decPick, cq = !strncmp(d.msg, "CQ ", 3);
    if (sel) tft.fillRoundRect(8, y, W - 16, DEC_ROW_H - 4, 8, EDGE);
    uint32_t s = d.ms / 1000;
    char line[96];
    snprintf(line, sizeof line, "%02lu%02lu%02lu %4d %5.1f %5u  %s", (unsigned long)(s / 3600 % 24),
             (unsigned long)(s / 60 % 60), (unsigned long)(s % 60), d.snr, d.dt10 / 10.0f, d.df, d.msg);
    tft.setTextColor(cq ? GREEN : (d.lowConf ? DIM : TEXT), sel ? EDGE : BG);
    tft.drawString(line, 24, y + DEC_ROW_H / 2 - 2);
    {
      char wc[12], wg[5];
      ft8Sender(d.msg, wc, wg);
      if (wc[0] && strcasecmp(wc, myCall)) drawWorkedMark(wc, W - 250, y + DEC_ROW_H / 2 - 2, sel ? EDGE : BG);
      tft.setFont(&fonts::FreeMonoBold18pt7b);
      tft.setTextDatum(middle_left);
    }
    int dist, brg;
    if (ft8DistBearing(d.msg, dist, brg)) {           // in SETUP > Distance's units
      char db[24];
      snprintf(db, sizeof db, "%d%s %d", dist, S.miles ? "mi" : "km", brg);
      tft.setTextDatum(middle_right);
      tft.setTextColor(ACCENT, sel ? EDGE : BG);
      tft.drawString(db, W - 24, y + DEC_ROW_H / 2 - 2);
      tft.setTextDatum(middle_left);
    }
  }
  if (!ft8Count) {
    tft.setFont(&fonts::FreeSans18pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(DIM, BG);
    tft.drawString("No decodes yet: jeSDR sends them in FT8/FT4 (WSJTX_UDP)", W / 2, H / 2);
  }
  drawStatusLine(decMsg[0] ? decMsg : "Tap a decode, then ANSWER to call that station (jeSDR logs the contacts it completes)",
                 decMsg[0] ? (strncmp(decMsg, "Logged", 6) ? AMBER : GREEN) : DIM);
  drawBot(0, 4, "CQ", GREEN);
  drawBot(1, 4, "ANSWER", decPick >= 0 ? ACCENT : EDGE);
  drawBot(2, 4, "LOG", decPick >= 0 ? ACCENT : EDGE);
  drawBot(3, 4, "HALT", RED);
  tft.endWrite();
}

void onDecPress(int x, int y) {
  if (hitSpk(x, y)) return;
  if (hitBack(x, y)) { decPick = -1; decMsg[0] = 0; drawAll(); return; }
  if (hitRight(x, y)) { ft8Clear(); decPick = -1; drawDecodesT5(); return; }
  if (y >= BOT_Y) {
    char why[48];
    if (inR(botBtn(0, 4), x, y)) {
      if (!txAllowed(why, sizeof why)) snprintf(decMsg, sizeof decMsg, "%s", why);
      else { macroCommand("ft8 cq", "CQ"); snprintf(decMsg, sizeof decMsg, "CQ: calling in the next slot"); }
    } else if (inR(botBtn(2, 4), x, y) && decPick >= 0) {
      Ft8Decode d = ft8[decPick];
      decPick = -1;
      decMsg[0] = 0;
      showLogFromDecode(d);
      return;
    } else if (inR(botBtn(1, 4), x, y) && decPick >= 0) {
      const Ft8Decode& d = ft8[decPick];
      if (!txAllowed(why, sizeof why)) snprintf(decMsg, sizeof decMsg, "%s", why);
      else { sendWsjtReply(d); snprintf(decMsg, sizeof decMsg, "answering: %.40s", d.msg); }
      decPick = -1;
    } else if (inR(botBtn(3, 4), x, y)) { macroCommand("ft8 halt", "HALT"); snprintf(decMsg, sizeof decMsg, "HALT sent"); }
    drawDecodesT5();
    return;
  }
  int r = (y - TITLE_H - 8) / DEC_ROW_H;
  if (r < 0 || r >= min(ft8Count, DEC_ROWS)) return;
  int idx = (ft8Head - 1 - r + 2 * FT8_MAX) % FT8_MAX;
  decPick = decPick == idx ? -1 : idx;
  drawDecodesT5();
}

// ---------------- spots ----------------
const int SPOT_ROW_H = 54, SPOT_ROWS = (BOT_Y - 12 - TITLE_H - 8) / SPOT_ROW_H;
Spot spotList[SPOT_MAX];
int spotN = 0, spotFirst = 0;
uint32_t spotsDrawnGen = 0, spotsDrawnAt = 0;

R spotLogR(int rowY) { return {W - 140, rowY + 5, 116, SPOT_ROW_H - 16}; }   // a row's LOG button

void drawSpotsT5() {
  page = PG_SPOTS;
  int all = spotSnapshot(spotList);
  int b = bandIndex(rig.freq);
  spotN = 0;                                           // this band only, by frequency
  for (int i = 0; i < all; i++) {
    if (b >= 0 && (spotList[i].hz < BANDS[b].lo || spotList[i].hz > BANDS[b].hi)) continue;
    spotList[spotN++] = spotList[i];
  }
  for (int i = 1; i < spotN; i++) {
    Spot t = spotList[i]; int j = i - 1;
    while (j >= 0 && spotList[j].hz > t.hz) { spotList[j + 1] = spotList[j]; j--; }
    spotList[j + 1] = t;
  }
  if (spotFirst >= spotN) spotFirst = 0;
  spotsDrawnGen = spotGen; spotsDrawnAt = millis();
  tft.startWrite();
  tft.fillScreen(BG);
  char t[48];
  snprintf(t, sizeof t, "Spots on %s (%d)", b >= 0 ? BANDS[b].name : "this band", spotN);
  drawTitle(t, spotN > SPOT_ROWS ? "More" : nullptr);
  static const char* SRC[3] = {"POTA", "cluster", "RBN"};
  uint32_t now = millis();
  for (int r = 0; r < SPOT_ROWS && spotFirst + r < spotN; r++) {
    const Spot& s = spotList[spotFirst + r];
    int y = TITLE_H + 8 + r * SPOT_ROW_H;
    tft.fillRoundRect(8, y, W - 16, SPOT_ROW_H - 6, 8, PANEL);
    char f[16], age[12];
    snprintf(f, sizeof f, "%.1f", s.hz / 1000.0);
    snprintf(age, sizeof age, "%lum", (unsigned long)((now - s.ms) / 60000));
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextDatum(middle_left);
    tft.setTextColor(ACCENT, PANEL);
    tft.drawString(f, 30, y + SPOT_ROW_H / 2 - 3);
    tft.setTextColor(TEXT, PANEL);
    tft.drawString(s.call, 250, y + SPOT_ROW_H / 2 - 3);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(DIM, PANEL);
    tft.drawString(s.mode, 470, y + SPOT_ROW_H / 2 - 3);
    tft.drawString(s.info, 560, y + SPOT_ROW_H / 2 - 3);
    tft.drawString(SRC[s.src % 3], 860, y + SPOT_ROW_H / 2 - 3);
    if (s.txHz) { tft.setTextColor(AMBER, PANEL); tft.drawString("split", 960, y + SPOT_ROW_H / 2 - 3); }
    tft.setTextDatum(middle_right);
    tft.setTextColor(DIM, PANEL);
    tft.drawString(age, W - 160, y + SPOT_ROW_H / 2 - 3);
    drawWorkedMark(s.call, 840, y + SPOT_ROW_H / 2 - 3, PANEL);
    R lb = spotLogR(y);
    tft.drawRoundRect(lb.x, lb.y, lb.w, lb.h, 8, GREEN);
    tft.setFont(&fonts::FreeSansBold12pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(GREEN, PANEL);
    tft.drawString("LOG", lb.x + lb.w / 2, lb.y + lb.h / 2);
  }
  if (!spotN) {
    tft.setFont(&fonts::FreeSans18pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(DIM, BG);
    tft.drawString("No spots on this band (the spot feeds are set on the web page)", W / 2, H / 2);
  }
  tft.endWrite();
}

void onSpotsPress(int x, int y) {
  if (hitBack(x, y)) { drawAll(); return; }
  if (hitRight(x, y)) { spotFirst += SPOT_ROWS; if (spotFirst >= spotN) spotFirst = 0; drawSpotsT5(); return; }
  int r = (y - TITLE_H - 8) / SPOT_ROW_H;
  if (y < TITLE_H + 8 || r < 0 || r >= SPOT_ROWS || spotFirst + r >= spotN) return;
  const Spot& s = spotList[spotFirst + r];
  if (x >= spotLogR(0).x - 10) { showLogFromSpot(s); return; }
  if (locked) return;
  tuneToSpot(s.hz, s.txHz);
  drawAll();
}

// ---------------- macros ----------------
R macroCellR(int i) { int w = (W - 32 - 3 * 14) / 4, h = 150; return {16 + (i % 4) * (w + 14), TITLE_H + 104 + (i / 4) * (h + 14), w, h}; }
R dxCallR() { return {16, TITLE_H + 12, 500, 80}; }
R dxRstR()  { return {532, TITLE_H + 12, 220, 80}; }

void drawMacrosT5() {
  page = PG_MACROS;
  tft.startWrite();
  tft.fillScreen(BG);
  bool ft = macroSet() == MS_FT;
  drawTitleSpk(macroSetName(true).c_str(), ft ? (ftEdit ? "Done" : "Edit") : nullptr);
  if (macroHasDx()) {                                  // {CALL} and {RST}
    R c = dxCallR(), r = dxRstR();
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextDatum(middle_left);
    for (int k = 0; k < 2; k++) {
      const R& b = k ? r : c;
      tft.fillRoundRect(b.x, b.y, b.w, b.h, 12, PANEL);
      tft.drawRoundRect(b.x, b.y, b.w, b.h, 12, ACCENT);
      tft.setTextColor(DIM, PANEL);
      tft.drawString(k ? "RST" : "CALL", b.x + 20, b.y + b.h / 2);
      tft.setTextColor(TEXT, PANEL);
      tft.drawString(k ? dxRst.c_str() : (dxCall.length() ? dxCall.c_str() : "--"), b.x + (k ? 100 : 120), b.y + b.h / 2);
    }
  }
  for (int i = 0; i < 8; i++) {
    char label[24], preview[100];
    bool hot;
    R b = macroCellR(i);
    if (!macroCellInfo(i, label, sizeof label, preview, sizeof preview, hot)) {
      tft.drawRoundRect(b.x, b.y, b.w, b.h, 14, EDGE);
      continue;
    }
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 14, hot ? EDGE : PANEL);
    tft.drawRoundRect(b.x, b.y, b.w, b.h, 14, hot ? AMBER : ACCENT);
    tft.setFont(&fonts::FreeSansBold24pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(TEXT, hot ? EDGE : PANEL);
    tft.drawString(label, b.x + b.w / 2, b.y + 55);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(DIM, hot ? EDGE : PANEL);
    String p = preview;
    while (p.length() > 1 && tft.textWidth(p.c_str()) > b.w - 20) p.remove(p.length() - 1);
    tft.drawString(p.c_str(), b.x + b.w / 2, b.y + 115);
  }
  drawStatusLine(macroStatus[0] ? macroStatus : "Tap a macro to send it; STOP ends any transmission",
                 macroStatus[0] ? AMBER : DIM);
  drawBot(0, 1, rig.ptt ? "STOP  (transmitting)" : "STOP", RED);
  tft.endWrite();
}

void onMacrosPress(int x, int y) {
  if (hitSpk(x, y)) return;
  if (hitBack(x, y)) { ftEdit = false; drawAll(); return; }
  if (hitRight(x, y) && macroSet() == MS_FT) { ftEdit = !ftEdit; drawMacrosT5(); return; }
  if (inR(botBtn(0, 1), x, y)) { macroStop(); drawMacrosT5(); return; }
  if (macroHasDx() && inR(dxCallR(), x, y)) { showKeys(KB_DXCALL, "Their call sign, for {CALL}", dxCall); return; }
  if (macroHasDx() && inR(dxRstR(), x, y))  { showKeys(KB_RST, "Report, for {RST}", dxRst); return; }
  for (int i = 0; i < 8; i++) {
    if (!inR(macroCellR(i), x, y)) continue;
    switch (macroRun(i)) {
      case MR_DECODES: drawDecodesT5(); return;
      case MR_EDIT_FT: showKeys(KB_FTM, "FT macro: LABEL|text, e.g. TNX|TNX 73 GL", S.ftm[ftEditIdx]); return;
    }
    drawMacrosT5();
    return;
  }
}

// ---------------- memory channels ----------------
int memPg = 0, memMode = 0;                            // 0 recall, 1 store, 2 delete
const int MEM_PP = 12;
R memCellR(int i) { int w = (W - 32 - 3 * 14) / 4, h = 140; return {16 + (i % 4) * (w + 14), TITLE_H + 16 + (i / 4) * (h + 14), w, h}; }

void drawMemT5() {
  page = PG_MEM;
  tft.startWrite();
  tft.fillScreen(BG);
  char t[32];
  snprintf(t, sizeof t, "Memories %d-%d", memPg * MEM_PP + 1, memPg * MEM_PP + MEM_PP);
  drawTitle(t, "Page");
  for (int k = 0; k < MEM_PP; k++) {
    int i = memPg * MEM_PP + k;
    R b = memCellR(k);
    const MemChan& m = mem[i];
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 14, m.hz ? PANEL : BG);
    tft.drawRoundRect(b.x, b.y, b.w, b.h, 14, m.hz ? ACCENT : EDGE);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextDatum(top_left);
    tft.setTextColor(DIM, m.hz ? PANEL : BG);
    char n[8];
    snprintf(n, sizeof n, "%d", i + 1);
    tft.drawString(n, b.x + 14, b.y + 10);
    tft.setTextDatum(middle_center);
    if (!m.hz) { tft.drawString("empty", b.x + b.w / 2, b.y + b.h / 2); continue; }
    char f[16];
    snprintf(f, sizeof f, "%.3f", m.hz / 1e6);
    tft.setFont(&fonts::FreeSansBold24pt7b);
    tft.setTextColor(TEXT, PANEL);
    tft.drawString(f, b.x + b.w / 2, b.y + b.h / 2);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(DIM, PANEL);
    tft.drawString((String(modeLabel(m.mode)) + (m.name[0] ? "  " + String(m.name) : String(""))).c_str(), b.x + b.w / 2, b.y + b.h - 22);
  }
  static const char* MODE_NAMES[3] = {"RECALL", "STORE", "DELETE"};
  for (int k = 0; k < 3; k++) drawBot(k, 3, MODE_NAMES[k], memMode == k ? (k == 2 ? RED : GREEN) : EDGE);
  tft.endWrite();
}

void onMemPress(int x, int y) {
  if (hitBack(x, y)) { memMode = 0; drawAll(); return; }
  if (hitRight(x, y)) { memPg = (memPg + 1) % (MEM_N / MEM_PP); drawMemT5(); return; }
  for (int k = 0; k < 3; k++) if (inR(botBtn(k, 3), x, y)) { memMode = k; drawMemT5(); return; }
  for (int k = 0; k < MEM_PP; k++) {
    if (!inR(memCellR(k), x, y)) continue;
    MemChan& m = mem[memPg * MEM_PP + k];
    if (memMode == 0 && m.hz) {
      if (!locked) { setFreq(m.hz); if (strcmp(m.mode, curMode())) setMode(m.mode); }
      drawAll();
      return;
    }
    if (memMode == 1) { m.hz = rig.freq; strncpy(m.mode, curMode(), sizeof m.mode - 1); m.mode[sizeof m.mode - 1] = 0; m.name[0] = 0; saveMems(); memMode = 0; }
    else if (memMode == 2) { m.hz = 0; saveMems(); memMode = 0; }
    drawMemT5();
    return;
  }
}

// ---------------- the recorder (HPSDR) ----------------
// A QSO: what's heard and what's sent, up to a minute. A message: the microphone, up to 20 s, to
// hear or to send (SEND keys the transmitter for its length; voice modes).
uint32_t recDrawnAt = 0;
void drawRecT5() {
  page = PG_REC;
  recDrawnAt = millis();
  bool ok = recBegin();
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Recorder", nullptr);
  int st = recState();
  static const char* const ST[6] = {"", "recording the QSO", "recording the message", "playing the QSO", "playing the message", "sending the message"};
  for (int k = 0; k < 2; k++) {
    bool qso = k == 0;
    int y = TITLE_H + 40 + k * 170;
    tft.fillRoundRect(16, y, W - 32, 150, 14, PANEL);
    tft.drawRoundRect(16, y, W - 32, 150, 14, EDGE);
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextDatum(top_left);
    tft.setTextColor(TEXT, PANEL);
    tft.drawString(qso ? "QSO" : "Message", 40, y + 20);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(DIM, PANEL);
    tft.drawString(qso ? "what's heard, and your side while you talk: up to 60 s"
                       : "the microphone alone: up to 20 s, to hear or to send (a voice keyer)", 40, y + 64);
    float len = recSecs(qso), max_ = qso ? 60 : 20;
    bool busy = (qso && (st == 1 || st == 3)) || (!qso && (st == 2 || st == 4 || st == 5));
    char b[80];
    if (!ok) snprintf(b, sizeof b, "no memory for the recorder");
    else if (busy && st >= 3) snprintf(b, sizeof b, "%s: %.0f of %.0f s", ST[st], recPosSecs(), len);
    else if (busy) snprintf(b, sizeof b, "%s: %.0f s of %.0f", ST[st], len, max_);
    else if (len > 0) snprintf(b, sizeof b, "%.0f s recorded", len);
    else snprintf(b, sizeof b, "empty");
    tft.setTextColor(busy ? (st == 5 ? RED : AMBER) : TEXT, PANEL);
    tft.drawString(b, 40, y + 104);
    int bx = 40 + 300, bw = (W - 32 - 300 - 48) * (busy && st >= 3 ? 1 : 0);
    if (busy && st >= 3 && len > 0) { tft.fillRect(bx, y + 112, (int)(bw * min(1.0f, recPosSecs() / len)), 12, ACCENT); }
  }
  drawBot(0, 6, "REC QSO", st == 1 ? RED : ACCENT);
  drawBot(1, 6, "PLAY QSO", st == 3 ? GREEN : ACCENT);
  drawBot(2, 6, "REC MSG", st == 2 ? RED : ACCENT);
  drawBot(3, 6, "PLAY MSG", st == 4 ? GREEN : ACCENT);
  drawBot(4, 6, "SEND MSG", st == 5 ? RED : (isCwMode() ? EDGE : AMBER));
  drawBot(5, 6, "STOP", st ? TEXT : EDGE);
  tft.endWrite();
}
void onRecPress(int x, int y) {
  if (hitBack(x, y)) { if (recState() == 3 || recState() == 4) recStop(); drawAll(); return; }
  for (int k = 0; k < 6; k++) {
    if (!inR(botBtn(k, 6), x, y)) continue;
    switch (k) {
      case 0: recStart(true); break;
      case 1: recPlay(true); break;
      case 2: recStart(false); break;
      case 3: recPlay(false); break;
      case 4: recSend(); break;
      case 5: recStop(); break;
    }
    drawRecT5();
    return;
  }
}

// ---------------- solar conditions ----------------
uint32_t condDrawnAt = 0;
void drawCondT5() {
  page = PG_COND;
  condDrawnAt = millis();
  solarDirty = false;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Conditions", "Refresh");
  SolarData sd;
  bool have = solarSnap(sd);
  if (!S.solar) {
    tft.setFont(&fonts::FreeSans18pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(DIM, BG);
    tft.drawString("Solar data is off (web page settings)", W / 2, H / 2);
    tft.endWrite();
    return;
  }
  const char* names[6] = {"SFI", "SSN", "A", "K", "X-ray", "Noise"};
  char vals[6][16];
  snprintf(vals[0], 16, "%d", sd.sfi); snprintf(vals[1], 16, "%d", sd.ssn);
  snprintf(vals[2], 16, "%d", sd.a);   snprintf(vals[3], 16, "%d", sd.k);
  snprintf(vals[4], 16, "%s", sd.xray); snprintf(vals[5], 16, "%s", sd.noise);
  for (int i = 0; i < 6; i++) {
    int x = 16 + (i % 3) * 210, y = TITLE_H + 24 + (i / 3) * 150;
    tft.fillRoundRect(x, y, 196, 136, 14, PANEL);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextDatum(top_center);
    tft.setTextColor(DIM, PANEL);
    tft.drawString(names[i], x + 98, y + 12);
    tft.setFont(&fonts::FreeSansBold24pt7b);
    tft.setTextDatum(middle_center);
    uint16_t c = TEXT;
    if (i == 3) c = sd.k >= 5 ? RED : (sd.k >= 3 ? AMBER : GREEN);
    tft.setTextColor(have ? c : DIM, PANEL);
    tft.drawString(have ? vals[i] : "--", x + 98, y + 84);
  }
  drawWorldMapT5({16, TITLE_H + 330, 520, 260});      // the grey line
  static const char* RATE[4] = {"--", "Poor", "Fair", "Good"};
  int tx = 680, ty = TITLE_H + 24;
  tft.fillRoundRect(tx, ty, W - tx - 16, 286, 14, PANEL);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(DIM, PANEL);
  tft.drawString("Day", tx + 300, ty + 30);
  tft.drawString("Night", tx + 470, ty + 30);
  for (int i = 0; i < 4; i++) {
    int y = ty + 80 + i * 52;
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextDatum(middle_left);
    tft.setTextColor(TEXT, PANEL);
    tft.drawString(SOLAR_BANDS[i], tx + 30, y);
    tft.setTextDatum(middle_center);
    for (int k = 0; k < 2; k++) {
      int r = have ? sd.band[i][k] : 0;
      tft.setTextColor(r == 3 ? GREEN : (r == 2 ? AMBER : (r == 1 ? RED : DIM)), PANEL);
      tft.drawString(RATE[r], tx + (k ? 470 : 300), y);
    }
  }
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(bottom_center);
  tft.setTextColor(DIM, BG);
  tft.drawString(have ? (String("hamqsl.com (N0NBH)  ") + sd.updated).c_str() : "fetching from hamqsl.com...", W / 2, H - 16);
  tft.endWrite();
}

void onCondPress(int x, int y) {
  if (hitBack(x, y)) { drawAll(); return; }
  if (hitRight(x, y) && S.solar) { solarWant = true; drawCondT5(); }
}

// ---------------- direct frequency entry (FREQ) ----------------
String feT5;
const char* FP_KEYS[16] = {"7", "8", "9", "Del", "4", "5", "6", "Clear", "1", "2", "3", "kHz", "0", ".", "", "MHz"};
R fpKey(int i) { int w = 250, h = 112, x0 = (W - 4 * w - 3 * 16) / 2; return {x0 + (i % 4) * (w + 16), TITLE_H + 120 + (i / 4) * (h + 12), w, h}; }

void drawFreqText() {
  tft.fillRoundRect(16, TITLE_H + 12, W - 32, 96, 14, PANEL);
  tft.drawRoundRect(16, TITLE_H + 12, W - 32, 96, 14, ACCENT);
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextSize(feT5.length() ? 1.5f : 1);
  tft.setTextDatum(middle_center);
  tft.setTextColor(feT5.length() ? TEXT : DIM, PANEL);
  tft.drawString(feT5.length() ? (feT5 + "_").c_str() : "type a frequency, then MHz or kHz", W / 2, TITLE_H + 60);
  tft.setTextSize(1);
}
void showFreqPad() {
  page = PG_FREQ;
  feT5 = "";
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Frequency", nullptr);
  drawFreqText();
  for (int i = 0; i < 16; i++) {
    if (!FP_KEYS[i][0]) continue;
    R k = fpKey(i);
    bool enter = !strcmp(FP_KEYS[i], "MHz") || !strcmp(FP_KEYS[i], "kHz");
    bool digit = isdigit((unsigned char)FP_KEYS[i][0]) || FP_KEYS[i][0] == '.';
    tft.fillRoundRect(k.x, k.y, k.w, k.h, 14, digit ? PANEL : EDGE);
    tft.drawRoundRect(k.x, k.y, k.w, k.h, 14, enter ? GREEN : EDGE);
    tft.setFont(digit ? &fonts::FreeSansBold24pt7b : &fonts::FreeSansBold18pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(enter ? GREEN : TEXT, digit ? PANEL : EDGE);
    tft.drawString(FP_KEYS[i], k.x + k.w / 2, k.y + k.h / 2);
  }
  tft.endWrite();
}
void onFreqPadPress(int x, int y) {
  if (hitBack(x, y)) { drawAll(); return; }
  for (int i = 0; i < 16; i++) {
    if (!FP_KEYS[i][0] || !inR(fpKey(i), x, y)) continue;
    const char* k = FP_KEYS[i];
    if (!strcmp(k, "Del")) { if (feT5.length()) feT5.remove(feT5.length() - 1); }
    else if (!strcmp(k, "Clear")) feT5 = "";
    else if (!strcmp(k, "MHz") || !strcmp(k, "kHz")) {
      double hz = atof(feT5.c_str()) * (k[0] == 'M' ? 1e6 : 1e3);
      if (hz >= 100000 && hz <= 60000000) { if (!locked) setFreq((uint32_t)(hz + 0.5)); drawAll(); return; }
      feT5 = "";                                          // out of range: start again
    } else if (feT5.length() < 10 && !(k[0] == '.' && feT5.indexOf(".") >= 0)) feT5 += k;
    tft.startWrite(); drawFreqText(); tft.endWrite();
    return;
  }
}

bool screensPress(int x, int y) {
  switch (page) {
    case PG_DEC:    onDecPress(x, y); return true;
    case PG_SPOTS:  onSpotsPress(x, y); return true;
    case PG_MACROS: onMacrosPress(x, y); return true;
    case PG_MEM:    onMemPress(x, y); return true;
    case PG_REC:    onRecPress(x, y); return true;
    case PG_COND:   onCondPress(x, y); return true;
    case PG_POWER:  onPowerPress(x, y); return true;
    case PG_HEARD:  onHeardPress(x, y); return true;
    case PG_FREQ:   onFreqPadPress(x, y); return true;
    case PG_LOG:    onLogListPress(x, y); return true;
    case PG_LOGF:   onLogFormPress(x, y); return true;
    default:        return false;
  }
}

void screensPoll() {                                   // live updates while a page shows
  static uint32_t toastSeen = 0, workedAt = 0;
  if (logToastAt != toastSeen && page == PG_DEC) {       // jeSDR logged an FT8 contact
    toastSeen = logToastAt;
    strlcpy(decMsg, logToast, sizeof decMsg);
    ft8Dirty = true;
  }
  if (workedDirty && (page == PG_DEC || page == PG_SPOTS) && millis() - workedAt > 1500) {   // NEW / WKD marks
    workedAt = millis();
    workedDirty = false;
    if (page == PG_DEC) ft8Dirty = true; else spotsDrawnGen = spotGen - 1;
  }
  logPoll();
  if (page == PG_DEC && ft8Dirty) drawDecodesT5();
  else if (page == PG_SPOTS && spotGen != spotsDrawnGen && millis() - spotsDrawnAt > 2000) drawSpotsT5();
  else if (page == PG_COND && (solarDirty || millis() - condDrawnAt > 60000)) drawCondT5();   // the grey line moves
  else if (page == PG_HEARD && heardDirty && millis() - heardDrawnAt > 3000) drawHeardT5();
  else if (page == PG_REC && millis() - recDrawnAt > (recState() ? 500u : 3000u)) drawRecT5();   // the times move
  else if (page == PG_MACROS) {
    static bool lastPtt = false;
    if (rig.ptt != lastPtt || jmodeChanged) { lastPtt = rig.ptt; jmodeChanged = false; drawMacrosT5(); }
  }
}
}  // namespace t5
