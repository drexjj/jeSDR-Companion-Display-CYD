// jeSDR's logbook on the smaller screens. The LOG tile opens the contact form (call, reports,
// grid, name, QTH, comment, park); the frequency and mode come from the radio and the date and
// time from jeSDR. "Book" lists the log, newest first, with a call search; tap a contact to edit
// or delete it. The FT8 decodes have LOG, the spot list a LOG button that makes the next tapped
// spot a contact, and both mark calls not worked yet (amber) or not on this band (blue) at the
// left edge. The link itself is in core/jlog.h. (part of the firmware build unit: included by main.cpp, in order)
#pragma once

LogQso cl;                                     // the contact on the form
bool clDelArm = false;
int clField = 0;
int clSavedSeen = 0;
const int LOG_FOOT_H = 30;
static const char* const CL_LABEL[8] = {"CALL", "GRID", "SENT", "RCVD", "NAME", "QTH", "NOTE", "PARK"};
char* clText(int i) {
  switch (i) {
    case 0: return cl.call;  case 1: return cl.grid; case 2: return cl.rstS; case 3: return cl.rstR;
    case 4: return cl.name;  case 5: return cl.qth;  case 6: return cl.comment; default: return cl.sigInfo;
  }
}
size_t clCap(int i) {
  switch (i) {
    case 0: return sizeof cl.call;  case 1: return sizeof cl.grid; case 2: return sizeof cl.rstS; case 3: return sizeof cl.rstR;
    case 4: return sizeof cl.name;  case 5: return sizeof cl.qth;  case 6: return sizeof cl.comment; default: return sizeof cl.sigInfo;
  }
}

// the form: two columns of four boxes, an information line, and the buttons
int clInfoH() { return 26; }
Rect clBox(int i) {
  int top = TITLE_H + 3, bot = L.H - LOG_FOOT_H - clInfoH();
  int rh = (bot - top) / 4, cw = (L.W - 6) / 2;
  Rect r = {(int16_t)(2 + (i % 2) * (cw + 2)), (int16_t)(top + (i / 2) * rh), (int16_t)cw, (int16_t)(rh - 3)};
  return r;
}
Rect logFootBtn(int i, int n) {
  int w = (L.W - 4 - (n - 1) * 3) / n;
  Rect r = {(int16_t)(2 + i * (w + 3)), (int16_t)(L.H - LOG_FOOT_H + 2), (int16_t)w, (int16_t)(LOG_FOOT_H - 4)};
  return r;
}
void drawLogFootBtn(int i, int n, const char* cap, uint16_t col) {
  Rect r = logFootBtn(i, n);
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, C_PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, col);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(col, C_PANEL);
  tft.drawString(cap, r.x + r.w / 2, r.y + r.h / 2, 2);
}

// amber: never worked; blue: not on this band; nothing: worked here, or not known yet
uint16_t workedColor(const char* call) {
  int st = workedState(call, bandIndex(rig.freq));
  return st == 0 ? C_AMBER : (st == 1 ? C_ACCENT : 0);
}

void clClear() {
  memset(&cl, 0, sizeof cl);
  strlcpy(cl.rstS, defaultRst(curMode()), sizeof cl.rstS);
  strlcpy(cl.rstR, defaultRst(curMode()), sizeof cl.rstR);
  clDelArm = false;
}

void drawLogForm() {
  logStatusDirty = workedDirty = false;
  clSavedSeen = logSavedId;
  bool edit = cl.id > 0;
  tft.fillScreen(C_BG);
  drawTitleBar(edit ? "Edit contact" : "Log a contact", "Close", "Book");
  for (int i = 0; i < 8; i++) {
    Rect r = clBox(i);
    const char* t = clText(i);
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, C_PANEL);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, i == 0 ? (edit ? C_AMBER : C_GREEN) : C_EDGE);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(C_DIM, C_PANEL);
    int lw = tft.drawString(CL_LABEL[i], r.x + 4, r.y + 3, 1);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(t[0] ? C_TEXT : C_EDGE, C_PANEL);
    int font = r.h >= 46 && i == 0 ? 4 : 2;         // the label above the value, or beside it on short boxes
    String v = t[0] ? String(t) : String(i == 0 ? "tap" : "");
    if (r.h < 30) tft.drawString(fitText(v, r.w - lw - 14, font), r.x + lw + 10, r.y + r.h / 2, font);
    else tft.drawString(fitText(v, r.w - 10, font), r.x + 5, r.y + 12 + (r.h - 12) / 2, font);
  }
  // the information line: when / where, and worked before
  int y = L.H - LOG_FOOT_H - clInfoH();
  char b[96];
  if (edit) snprintf(b, sizeof b, "%.4s-%.2s-%.2s %.2s:%.2sz  %.4f %s %s", cl.date, cl.date + 4, cl.date + 6, cl.time, cl.time + 2,
                     atof(cl.freq), cl.band, cl.sub[0] && strcmp(cl.mode, "SSB") ? cl.sub : cl.mode);
  else if (cl.freq[0]) snprintf(b, sizeof b, "%.4f MHz %s (the spot)", atof(cl.freq), cl.mode);
  else snprintf(b, sizeof b, "%.4f MHz %s (the radio)", rig.freq / 1e6, curMode());
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(C_ACCENT, C_BG);
  tft.drawString(fitText(b, L.W - 6, 1), 3, y + 1, 1);
  const char* st = logStatus;
  uint16_t sc = C_AMBER;
  if (!st[0] && !edit && strlen(cl.call) >= 3) {
    int w = workedState(cl.call, bandIndex(rig.freq));
    const WorkedRec* wr = workedRec(cl.call);
    if (w < 0) { snprintf(b, sizeof b, logDownAt ? "can't reach jeSDR's logbook" : "worked before? asking jeSDR..."); sc = C_DIM; }
    else if (w == 0) { snprintf(b, sizeof b, "%s: a new one", cl.call); sc = C_AMBER; }
    else { snprintf(b, sizeof b, "worked %dx, %s, last %s%s", wr->count, wr->modes, wr->last, w == 1 ? " (new band)" : ""); sc = w == 2 ? C_GREEN : C_ACCENT; }
    st = b;
  } else if (st[0] && (!strncmp(st, "Logged", 6) || !strcmp(st, "Saved") || !strcmp(st, "Deleted"))) sc = C_GREEN;
  tft.setTextColor(sc, C_BG);
  tft.drawString(fitText(st, L.W - 6, 1), 3, y + 13, 1);
  if (edit) {
    drawLogFootBtn(0, 3, "SAVE", C_GREEN);
    drawLogFootBtn(1, 3, clDelArm ? "SURE?" : "DELETE", C_RED);
    drawLogFootBtn(2, 3, "CANCEL", C_DIM);
  } else {
    drawLogFootBtn(0, 2, "LOG IT", cl.call[0] ? C_GREEN : C_EDGE);
    drawLogFootBtn(1, 2, "CLEAR", C_DIM);
  }
}

void showLogForm(const char* call) {
  screen = SCR_LOG;
  panelCtl = -1;
  clClear();
  if (call && call[0]) strlcpy(cl.call, call, sizeof cl.call);
  logStatus[0] = 0;
  drawLogForm();
}

void logFromDecode(const Ft8Decode& d) {
  char call[12], grid[5];
  ft8Sender(d.msg, call, grid);
  showLogForm(call);
  strlcpy(cl.grid, grid, sizeof cl.grid);
  snprintf(cl.rstS, sizeof cl.rstS, "%+03d", d.snr);
  cl.rstR[0] = 0;
  drawLogForm();
}

void logFromSpot(const Spot& s) {
  showLogForm(s.call);
  if (labs((long)s.hz - (long)rig.freq) > 3000) {    // not tuned to it: the spot's frequency and mode
    snprintf(cl.freq, sizeof cl.freq, "%.6f", s.hz / 1e6);
    const char *m, *sm;
    adifMode(s.mode[0] ? s.mode : curMode(), m, sm);
    strlcpy(cl.mode, m, sizeof cl.mode);
    strlcpy(cl.sub, sm, sizeof cl.sub);
    strlcpy(cl.rstS, defaultRst(s.mode), sizeof cl.rstS);
    strlcpy(cl.rstR, defaultRst(s.mode), sizeof cl.rstR);
  }
  if (s.src == SP_POTA && s.info[0]) { strcpy(cl.sig, "POTA"); strlcpy(cl.sigInfo, s.info, sizeof cl.sigInfo); }
  drawLogForm();
}

void onLogFormPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) { if (cl.id > 0) showLogList(); else showMain(); }
    else if (x > L.W - 72) showLogList();
    return;
  }
  if (y >= L.H - LOG_FOOT_H) {
    if (cl.id > 0) {
      if (inRect(x, y, logFootBtn(0, 3))) { if (logSave(cl)) { showLogList(); return; } }
      else if (inRect(x, y, logFootBtn(1, 3))) {
        if (!clDelArm) clDelArm = true;
        else { logDelete(cl.id); clDelArm = false; showLogList(); return; }
      } else if (inRect(x, y, logFootBtn(2, 3))) { showLogList(); return; }
    } else {
      if (inRect(x, y, logFootBtn(0, 2)) && cl.call[0]) { logSavedId = 0; clSavedSeen = 0; logSave(cl); }
      else if (inRect(x, y, logFootBtn(1, 2))) { clClear(); logStatus[0] = 0; }
    }
    drawLogForm();
    return;
  }
  for (int i = 0; i < 8; i++) {
    if (!inRect(x, y, clBox(i))) continue;
    clField = i;
    static const char* const P[8] = {"Their call sign", "Their grid square (e.g. FN31pr)", "Report sent", "Report received",
                                     "Their name", "Their QTH", "Comment", "POTA park (e.g. US-1234)"};
    showKeyboard(KT_LOGF, P[i], clText(i));
    return;
  }
}

// ---------------- the list ----------------
const int LL_RH = 22;
int llRows() { return max(1, (L.H - TITLE_H - LOG_FOOT_H - 16) / LL_RH); }
int llWant = LOG_PAGE;                         // contacts per page, to fit this screen

void drawLogList() {
  logListDirty = logStatusDirty = false;
  tft.fillScreen(C_BG);
  char t[40];
  if (logTotal < 0) snprintf(t, sizeof t, "Logbook");
  else if (logQuery[0]) snprintf(t, sizeof t, "%s: %d of %d", logQuery, (int)logTotal, (int)logAll);
  else snprintf(t, sizeof t, "Logbook (%d)", (int)logTotal);
  drawTitleBar(t, "Close", logQuery[0] ? "All" : "Find");
  int n = logTotal < 0 ? 0 : min((int)logItemsN, llRows());
  bool wide = L.W >= 400;
  for (int r = 0; r < n; r++) {
    const LogQso& q = logItems[r];
    int y = TITLE_H + 2 + r * LL_RH, cy = y + LL_RH / 2;
    uint16_t bg = (r & 1) ? C_PANEL : C_BG;
    if (r & 1) tft.fillRect(0, y, L.W, LL_RH, C_PANEL);
    char b[48];
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(C_DIM, bg);
    if (wide) snprintf(b, sizeof b, "%.4s-%.2s-%.2s %.4s", q.date, q.date + 4, q.date + 6, q.time);
    else snprintf(b, sizeof b, "%.2s/%.2s %.4s", q.date + 4, q.date + 6, q.time);
    int x = 3 + tft.drawString(b, 3, cy, 1) + 6;
    tft.setTextColor(C_TEXT, bg);
    tft.drawString(q.call, x, cy, 2);
    x += 84;
    tft.setTextColor(C_ACCENT, bg);
    snprintf(b, sizeof b, "%s %s", q.band, q.sub[0] && strcmp(q.mode, "SSB") ? q.sub : q.mode);
    x += tft.drawString(b, x, cy, 1) + 8;
    String rest = q.rstS[0] || q.rstR[0] ? String(q.rstS) + "/" + q.rstR : String();
    if (q.name[0]) rest += String(" ") + q.name;
    if (q.grid[0]) rest += String(" ") + q.grid;
    if (q.sigInfo[0]) rest += String(" ") + q.sigInfo;
    if (wide && q.comment[0]) rest += String(" ") + q.comment;
    tft.setTextColor(C_DIM, bg);
    if (x < L.W - 20) tft.drawString(fitText(rest, L.W - x - 3, 1), x, cy, 1);
  }
  tft.setTextDatum(MC_DATUM);
  int sy = L.H - LOG_FOOT_H - 8;
  if (!n) {
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(logTotal < 0 ? (logStatus[0] ? logStatus : "Reading jeSDR's logbook...")
                                : (logQuery[0] ? "No contacts with that call" : "The log is empty"),
                   L.W / 2, (TITLE_H + sy) / 2, 2);
  } else {
    char s[48];
    snprintf(s, sizeof s, "%d-%d of %d  (tap one to edit)", (int)logOffset + 1, (int)logOffset + n, (int)logTotal);
    bool ok = !logStatus[0] || !strncmp(logStatus, "Logged", 6) || !strcmp(logStatus, "Saved") || !strcmp(logStatus, "Deleted");
    tft.setTextColor(ok ? C_DIM : C_AMBER, C_BG);
    tft.drawString(fitText(ok ? s : logStatus, L.W - 6, 1), L.W / 2, sy, 1);
  }
  drawLogFootBtn(0, 3, "NEWER", logOffset > 0 ? C_ACCENT : C_EDGE);
  drawLogFootBtn(1, 3, "NEW", C_GREEN);
  drawLogFootBtn(2, 3, "OLDER", logTotal > logOffset + llWant ? C_ACCENT : C_EDGE);
}

bool llAsk(int offset) {                        // a page that fits this screen
  llWant = min(LOG_PAGE, llRows());
  if (offset < 0) offset = 0;
  String j = String("{\"t\":\"log_list\",\"q\":") + jq(logQuery) + ",\"offset\":" + offset + ",\"limit\":" + llWant + "}";
  return logQueue(LJ_LIST, j, offset);
}

void showLogList() {
  screen = SCR_LOGL;
  panelCtl = -1;
  if (logTotal < 0 || logChanged) { logChanged = false; logTotal = -1; llAsk(logOffset); }
  drawLogList();
}

void onLogListPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) { logStatus[0] = 0; showMain(); }
    else if (x > L.W - 72) {
      if (logQuery[0]) { logQuery[0] = 0; logOffset = 0; logTotal = -1; llAsk(0); drawLogList(); }
      else showKeyboard(KT_LOGQ, "Show contacts whose call contains", "");
    }
    return;
  }
  if (y >= L.H - LOG_FOOT_H) {
    if (inRect(x, y, logFootBtn(0, 3)) && logOffset > 0) llAsk(logOffset - llWant);
    else if (inRect(x, y, logFootBtn(2, 3)) && logTotal > logOffset + llWant) llAsk(logOffset + llWant);
    else if (inRect(x, y, logFootBtn(1, 3))) showLogForm("");
    return;
  }
  int r = (y - TITLE_H - 2) / LL_RH;
  if (r < 0 || r >= min((int)logItemsN, llRows()) || logTotal < 0) return;
  cl = logItems[r];
  clDelArm = false;
  logStatus[0] = 0;
  screen = SCR_LOG;
  drawLogForm();
}

// the keyboard's OK (ok) or Cancel for a form box or the search
void logKeysDone(bool ok, KeyTarget t, String text) {
  if (t == KT_LOGQ) {
    if (ok) {
      text.trim();
      text.toUpperCase();
      strlcpy(logQuery, text.c_str(), sizeof logQuery);
      logOffset = 0;
      logTotal = -1;
      llAsk(0);
    }
    screen = SCR_LOGL;
    drawLogList();
    return;
  }
  if (ok) {
    text.trim();
    if (clField == 0 || clField == 7) text.toUpperCase();
    if (clField == 1) for (unsigned i = 0; i < text.length(); i++) text.setCharAt(i, i < 2 ? toupper(text[i]) : tolower(text[i]));
    strlcpy(clText(clField), text.c_str(), clCap(clField));
    clDelArm = false;
  }
  screen = SCR_LOG;
  drawLogForm();
}

void logScreensPoll() {
  if (screen == SCR_LOGL) {
    if (logChanged) { logChanged = false; llAsk(logOffset); }
    if (logListDirty || logStatusDirty) drawLogList();
  } else if (screen == SCR_LOG) {
    if (logSavedId && logSavedId != clSavedSeen && cl.id == 0) {   // logged: an empty form for the next one
      char keep[sizeof logStatus];
      strlcpy(keep, logStatus, sizeof keep);
      clClear();
      strlcpy(logStatus, keep, sizeof logStatus);
      drawLogForm();
    } else if (logStatusDirty || workedDirty) drawLogForm();
  } else if (logChanged) { logChanged = false; logTotal = -1; }
  if (workedDirty && (screen == SCR_DECODES || screen == SCR_SPOTS)) {   // the worked marks
    static uint32_t at = 0;
    if (millis() - at > 1500) {
      at = millis();
      workedDirty = false;
      if (screen == SCR_DECODES) ft8Dirty = true; else splGen = spotGen - 1;
    }
  }
  static uint32_t toastSeen = 0;                 // jeSDR logged an FT8 contact
  if (logToastAt && logToastAt != toastSeen) {
    toastSeen = logToastAt;
    if (screen == SCR_DECODES) { setDecStatus(logToast); ft8Dirty = true; }
    else if (screen == SCR_MAIN) dSub = true;
  }
  static uint32_t toastOff = 0;
  if (logToastAt && logToastAt != toastOff && millis() - logToastAt > 10000) { toastOff = logToastAt; if (screen == SCR_MAIN) dSub = true; }
}
