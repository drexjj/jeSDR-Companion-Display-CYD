// M5Stack Tab5 screen: jeSDR's logbook. The LOG tile opens the contact form (call, reports,
// name, QTH, grid, comment, park); the frequency and mode come from the radio and the date and
// time from jeSDR. LOGBOOK on the form lists the log, newest first, with a call search; tap a
// contact to edit or delete it. The FT8 decodes and spots pages have LOG too, and mark the
// calls you haven't worked (NEW), haven't worked on this band (NEW BAND) or have (WKD).
// The link itself is in core/jlog.h. (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
LogQso lf;                                     // the contact on the form
bool lfDelArm = false;                         // DELETE tapped once: tap again to delete
int lfField = 0;                               // the field the keyboard is filling
int lfSavedSeen = 0;

struct LogField { const char* label; char* text; size_t cap; R r; };
const int LF_Y1 = TITLE_H + 14, LF_Y2 = LF_Y1 + 100, LF_Y3 = LF_Y2 + 100, LF_H = 86;
LogField lfFields[8] = {
  {"CALL",     lf.call,    sizeof lf.call,    {16,  LF_Y1, 420, LF_H}},
  {"SENT",     lf.rstS,    sizeof lf.rstS,    {450, LF_Y1, 200, LF_H}},
  {"RCVD",     lf.rstR,    sizeof lf.rstR,    {664, LF_Y1, 200, LF_H}},
  {"GRID",     lf.grid,    sizeof lf.grid,    {878, LF_Y1, 386, LF_H}},
  {"NAME",     lf.name,    sizeof lf.name,    {16,  LF_Y2, 520, LF_H}},
  {"QTH",      lf.qth,     sizeof lf.qth,     {550, LF_Y2, 714, LF_H}},
  {"COMMENT",  lf.comment, sizeof lf.comment, {16,  LF_Y3, 860, LF_H}},
  {"PARK",     lf.sigInfo, sizeof lf.sigInfo, {890, LF_Y3, 374, LF_H}},
};

// "NEW" / "NEW BAND" / "WKD" for a call, drawn with its right edge at x; returns its width
int drawWorkedMark(const char* call, int x, int y, uint16_t bg, lgfx::LovyanGFX* g) {
  if (!g) g = &tft;
  int st = workedState(call, bandIndex(rig.freq));
  if (st < 0) return 0;
  static const char* const TXT[] = {"NEW", "NEW BAND", "WKD"};
  uint16_t col = st == 0 ? AMBER : (st == 1 ? ACCENT : DIM);
  g->setFont(&fonts::FreeSansBold12pt7b);
  g->setTextDatum(middle_right);
  g->setTextColor(col, bg);
  return g->drawString(TXT[st], x, y);
}

void lfClear() {
  memset(&lf, 0, sizeof lf);
  const char* m = curMode();
  strlcpy(lf.rstS, defaultRst(m), sizeof lf.rstS);
  strlcpy(lf.rstR, defaultRst(m), sizeof lf.rstR);
  lfDelArm = false;
}

void drawLogField(int i) {
  const LogField& f = lfFields[i];
  bool edit = lf.id > 0;
  tft.fillRoundRect(f.r.x, f.r.y, f.r.w, f.r.h, 12, PANEL);
  tft.drawRoundRect(f.r.x, f.r.y, f.r.w, f.r.h, 12, i == 0 ? (edit ? AMBER : GREEN) : EDGE);
  tft.setFont(&fonts::FreeSans9pt7b);
  tft.setTextDatum(top_left);
  tft.setTextColor(DIM, PANEL);
  tft.drawString(f.label, f.r.x + 14, f.r.y + 8);
  tft.setFont(i == 0 ? &fonts::FreeSansBold24pt7b : &fonts::FreeSansBold18pt7b);
  tft.setTextDatum(middle_left);
  tft.setTextColor(f.text[0] ? TEXT : DIM, PANEL);
  String t = f.text[0] ? f.text : (i == 0 ? "tap to enter" : "");
  while (t.length() > 1 && tft.textWidth(t.c_str()) > f.r.w - 28) t.remove(t.length() - 1);
  tft.drawString(t.c_str(), f.r.x + 14, f.r.y + f.r.h / 2 + 10);
}

void drawLogInfo() {                               // the radio / when line and worked before
  const int y = LF_Y3 + LF_H + 16;
  tft.fillRect(0, y, W, BOT_Y - 44 - y, BG);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextDatum(top_left);
  char b[120];
  if (lf.id > 0) {
    double mhz = atof(lf.freq);
    snprintf(b, sizeof b, "%.4s-%.2s-%.2s  %.2s:%.2sz    %.4f MHz  %s    %s %s", lf.date, lf.date + 4, lf.date + 6,
             lf.time, lf.time + 2, mhz, lf.band, lf.mode, lf.sub);
  } else if (lf.freq[0]) {
    snprintf(b, sizeof b, "%.4f MHz  %s    (from the spot)", atof(lf.freq), lf.mode[0] ? lf.mode : curMode());
  } else {
    int bi = bandIndex(rig.freq);
    snprintf(b, sizeof b, "%.4f MHz  %s  %s    (from the radio; jeSDR adds the date and time)",
             rig.freq / 1e6, bi >= 0 ? BANDS[bi].name : "", curMode());
  }
  tft.setTextColor(ACCENT, BG);
  tft.drawString(b, 24, y);
  if (strlen(lf.call) < 3 || lf.id > 0) return;    // worked before: for a new contact
  int st = workedState(lf.call, bandIndex(rig.freq));
  const WorkedRec* w = workedRec(lf.call);
  if (st < 0) {
    tft.setTextColor(DIM, BG);
    snprintf(b, sizeof b, logDownAt ? "Worked before: can't reach jeSDR's logbook" : "Worked before: looking it up...");
  } else if (st == 0) {
    tft.setTextColor(AMBER, BG);
    snprintf(b, sizeof b, "%s: not in the log yet (a new one)", lf.call);
  } else {
    char bands[64] = "";
    for (int i = 0; i < NBANDS; i++)
      if (w->bands & (1 << i)) { strlcat(bands, BANDS[i].name, sizeof bands); strlcat(bands, " ", sizeof bands); }
    tft.setTextColor(st == 2 ? GREEN : ACCENT, BG);
    snprintf(b, sizeof b, "Worked %d time%s:  %s  %s   last %s%s", w->count, w->count == 1 ? "" : "s", bands, w->modes,
             w->last, st == 1 ? "   (new on this band)" : "");
  }
  tft.drawString(b, 24, y + 46);
}

void drawLogFormT5() {
  page = PG_LOGF;
  logStatusDirty = workedDirty = false;
  lfSavedSeen = logSavedId;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle(lf.id > 0 ? "Edit contact" : "Log a contact", "Logbook");
  for (int i = 0; i < 8; i++) drawLogField(i);
  drawLogInfo();
  bool hot = logStatus[0] && strncmp(logStatus, "Logged", 6) && strcmp(logStatus, "Saved") && strcmp(logStatus, "Deleted");
  drawStatusLine(logStatus[0] ? logStatus : (lf.id > 0 ? "Tap a box to change it; SAVE writes it to jeSDR's log"
                                                         : "Tap a box to fill it in; LOG IT sends the contact to jeSDR's log"),
                 logStatus[0] ? (hot ? AMBER : GREEN) : DIM);
  if (lf.id > 0) {
    drawBot(0, 3, "SAVE", GREEN);
    drawBot(1, 3, lfDelArm ? "DELETE?" : "DELETE", RED);
    drawBot(2, 3, "CANCEL", DIM);
  } else {
    drawBot(0, 2, "LOG IT", lf.call[0] ? GREEN : EDGE);
    drawBot(1, 2, "CLEAR", DIM);
  }
  tft.endWrite();
}

// open the form for a new contact (call may be empty)
void showLogForm(const char* call) {
  lfClear();
  if (call && call[0]) strlcpy(lf.call, call, sizeof lf.call);
  logStatus[0] = 0;
  drawLogFormT5();
}

void showLogFromDecode(const Ft8Decode& d) {
  char call[12], grid[5];
  ft8Sender(d.msg, call, grid);
  lfClear();
  strlcpy(lf.call, call, sizeof lf.call);
  strlcpy(lf.grid, grid, sizeof lf.grid);
  snprintf(lf.rstS, sizeof lf.rstS, "%+03d", d.snr);
  lf.rstR[0] = 0;
  logStatus[0] = 0;
  drawLogFormT5();
}

void showLogFromSpot(const Spot& s) {
  lfClear();
  strlcpy(lf.call, s.call, sizeof lf.call);
  if (labs((long)s.hz - (long)rig.freq) > 3000) {    // not tuned to it: the spot's frequency and mode
    snprintf(lf.freq, sizeof lf.freq, "%.6f", s.hz / 1e6);
    const char *m, *sm;
    adifMode(s.mode[0] ? s.mode : curMode(), m, sm);
    strlcpy(lf.mode, m, sizeof lf.mode);
    strlcpy(lf.sub, sm, sizeof lf.sub);
    strlcpy(lf.rstS, defaultRst(s.mode), sizeof lf.rstS);
    strlcpy(lf.rstR, defaultRst(s.mode), sizeof lf.rstR);
  }
  if (s.src == SP_POTA && s.info[0]) { strcpy(lf.sig, "POTA"); strlcpy(lf.sigInfo, s.info, sizeof lf.sigInfo); }
  logStatus[0] = 0;
  drawLogFormT5();
}

void drawLogListT5();
void onLogFormPress(int x, int y) {
  if (hitBack(x, y)) { if (lf.id > 0) drawLogListT5(); else drawAll(); return; }
  if (hitRight(x, y)) { drawLogListT5(); return; }
  if (y >= BOT_Y) {
    if (lf.id > 0) {
      if (inR(botBtn(0, 3), x, y)) { if (logSave(lf)) { lfDelArm = false; drawLogListT5(); return; } }
      else if (inR(botBtn(1, 3), x, y)) {
        if (!lfDelArm) lfDelArm = true;
        else { logDelete(lf.id); lfDelArm = false; drawLogListT5(); return; }
      } else if (inR(botBtn(2, 3), x, y)) { drawLogListT5(); return; }
    } else {
      if (inR(botBtn(0, 2), x, y) && lf.call[0]) { logSavedId = 0; lfSavedSeen = 0; logSave(lf); }
      else if (inR(botBtn(1, 2), x, y)) { lfClear(); logStatus[0] = 0; }
    }
    drawLogFormT5();
    return;
  }
  for (int i = 0; i < 8; i++) {
    if (!inR(lfFields[i].r, x, y)) continue;
    lfField = i;
    char p[64];
    snprintf(p, sizeof p, "%s%s", lfFields[i].label, i == 7 ? " (POTA park, e.g. US-1234)" : "");
    showKeys(KB_LOGF, p, lfFields[i].text);
    return;
  }
}

// the keyboard's OK for a form field or the search
void logKbDone(KbFor f, const String& t) {
  if (f == KB_LOGQ) {
    String q = t;
    q.trim();
    q.toUpperCase();
    strlcpy(logQuery, q.c_str(), sizeof logQuery);
    logOffset = 0;
    logTotal = -1;
    logList(0);
    drawLogListT5();
    return;
  }
  LogField& fl = lfFields[lfField];
  String v = t;
  v.trim();
  if (lfField == 0) v.toUpperCase();
  if (lfField == 3) {                              // grid: FN31pr
    for (unsigned i = 0; i < v.length(); i++) v.setCharAt(i, i < 2 ? toupper(v[i]) : tolower(v[i]));
  }
  if (lfField == 7) v.toUpperCase();
  strlcpy(fl.text, v.c_str(), fl.cap);
  lfDelArm = false;
  drawLogFormT5();
}

// ---------------- the list ----------------
const int LL_ROW_H = (BOT_Y - 44 - TITLE_H - 8) / LOG_PAGE;

void drawLogListT5() {
  page = PG_LOG;
  logListDirty = false;
  logStatusDirty = false;
  if (logTotal < 0 && !logBusy) logList(logOffset);
  tft.startWrite();
  tft.fillScreen(BG);
  char t[64];
  if (logTotal < 0) snprintf(t, sizeof t, "Logbook");
  else if (logQuery[0]) snprintf(t, sizeof t, "Logbook: %s (%d of %d)", logQuery, logTotal, logAll);
  else snprintf(t, sizeof t, "Logbook (%d)", logTotal);
  drawTitle(t, logQuery[0] ? "Show all" : "Search");
  int n = logTotal < 0 ? 0 : logItemsN;
  for (int r = 0; r < n; r++) {
    const LogQso& q = logItems[r];
    int y = TITLE_H + 8 + r * LL_ROW_H, cy = y + LL_ROW_H / 2 - 2;
    tft.fillRoundRect(8, y, W - 16, LL_ROW_H - 4, 8, PANEL);
    char b[64];
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextDatum(middle_left);
    tft.setTextColor(DIM, PANEL);
    snprintf(b, sizeof b, "%.4s-%.2s-%.2s %.2s%.2sz", q.date, q.date + 4, q.date + 6, q.time, q.time + 2);
    tft.drawString(b, 24, cy);
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextColor(TEXT, PANEL);
    tft.drawString(q.call, 270, cy);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(ACCENT, PANEL);
    tft.drawString(q.band, 490, cy);
    tft.drawString(q.sub[0] && strcmp(q.mode, "SSB") ? q.sub : q.mode, 580, cy);
    tft.setTextColor(DIM, PANEL);
    snprintf(b, sizeof b, "%s/%s", q.rstS[0] ? q.rstS : "-", q.rstR[0] ? q.rstR : "-");
    tft.drawString(b, 740, cy);
    String rest;
    auto addPart = [&](const char* s) { if (s[0]) { if (rest.length()) rest += "  "; rest += s; } };
    addPart(q.name); addPart(q.grid); addPart(q.sigInfo); addPart(q.qth); addPart(q.comment);
    while (rest.length() > 1 && tft.textWidth(rest.c_str()) > W - 24 - 880) rest.remove(rest.length() - 1);
    tft.setTextColor(TEXT, PANEL);
    tft.drawString(rest.c_str(), 880, cy);
  }
  if (!n) {
    tft.setFont(&fonts::FreeSans18pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(DIM, BG);
    tft.drawString(logTotal < 0 ? (logStatus[0] ? logStatus : "Reading jeSDR's logbook...")
                                : (logQuery[0] ? "No contacts with that call" : "The log is empty"), W / 2, H / 2 - 40);
  }
  char s[80];
  if (logTotal > 0) snprintf(s, sizeof s, "%d-%d of %d, newest first.  Tap a contact to edit it.", logOffset + 1, logOffset + n, logTotal);
  bool ok = !logStatus[0] || !strncmp(logStatus, "Logged", 6) || !strcmp(logStatus, "Saved") || !strcmp(logStatus, "Deleted");
  drawStatusLine(logStatus[0] && logTotal >= 0 && !ok ? logStatus : (logTotal > 0 ? s : ""), ok ? DIM : AMBER);
  drawBot(0, 3, "NEWER", logOffset > 0 ? ACCENT : EDGE);
  drawBot(1, 3, "NEW QSO", GREEN);
  drawBot(2, 3, "OLDER", logTotal > logOffset + LOG_PAGE ? ACCENT : EDGE);
  tft.endWrite();
}

void onLogListPress(int x, int y) {
  if (hitBack(x, y)) { logStatus[0] = 0; drawAll(); return; }
  if (hitRight(x, y)) {
    if (logQuery[0]) { logQuery[0] = 0; logOffset = 0; logTotal = -1; logList(0); drawLogListT5(); }
    else showKeys(KB_LOGQ, "Show contacts whose call contains:", "");
    return;
  }
  if (y >= BOT_Y) {
    if (inR(botBtn(0, 3), x, y) && logOffset > 0) logList(logOffset - LOG_PAGE);
    else if (inR(botBtn(2, 3), x, y) && logTotal > logOffset + LOG_PAGE) logList(logOffset + LOG_PAGE);
    else if (inR(botBtn(1, 3), x, y)) { showLogForm(""); return; }
    return;                                        // the page redraws when it arrives
  }
  int r = (y - TITLE_H - 8) / LL_ROW_H;
  if (y < TITLE_H + 8 || r < 0 || r >= logItemsN || logTotal < 0) return;
  lf = logItems[r];
  lfDelArm = false;
  logStatus[0] = 0;
  drawLogFormT5();
}

void logPoll() {                                   // live updates while a logbook page shows
  if (page == PG_LOG) {
    if (logChanged) { logChanged = false; logList(logOffset); }
    if (logListDirty || (logStatusDirty && logTotal < 0)) drawLogListT5();
    else if (logStatusDirty) drawLogListT5();
  } else if (page == PG_LOGF) {
    if (logSavedId && logSavedId != lfSavedSeen && lf.id == 0) {   // logged: an empty form for the next one
      char keep[sizeof logStatus];
      strlcpy(keep, logStatus, sizeof keep);
      lfClear();
      strlcpy(logStatus, keep, sizeof logStatus);
      drawLogFormT5();
    } else if (logStatusDirty || workedDirty) drawLogFormT5();
  }
  if (logChanged && page != PG_LOG) { logChanged = false; logTotal = -1; }   // read again when next opened
}
}  // namespace t5
