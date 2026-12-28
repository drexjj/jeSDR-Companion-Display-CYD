// jeSDR's logbook, from the display: log a contact, browse and search the log, edit and delete,
// and "worked before?" for a call.
//
// jeSDR keeps the log (an ADIF file) and answers JSON requests on its web interface's WebSocket
// (logbook.h in jeSDR): log_add, log_list, log_update, log_delete, log_lookup. A task of its
// own opens that WebSocket only while there is work (and keeps it a while after, for the next
// request), signs in with the web password when jeSDR asks for one, and asks for one small
// spectrum frame a second so the connection isn't flooded with waterfall data.
//
// jeSDR logs the FT8 contacts its own FT8 completes (the CQ / ANSWER the display drives); it
// then tells every screen {"t":"ft8_logged","call":..}: the display shows "Logged <call>".
// (part of the firmware build unit: included by main.cpp)
#pragma once

// ---------------- reads that wait without spinning ----------------
// Arduino's Stream timeouts (readStringUntil, readBytes) busy-wait. On a task that waits seconds
// for a radio that's restarting (it takes the connection but says nothing), that starves the idle
// task and the watchdog restarts the display. These sleep between checks instead.
String netReadLine(Client* c, uint32_t ms) {
  String s;
  uint32_t t0 = millis();
  for (;;) {
    while (c->available()) {
      int ch = c->read();
      if (ch < 0) break;
      if (ch == '\n') return s;
      if (s.length() < 512) s += (char)ch;
    }
    if (!c->connected() || millis() - t0 >= ms) return s;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}
bool netReadExact(Client* c, uint8_t* b, size_t n, uint32_t ms) {
  size_t got = 0;
  uint32_t t0 = millis();
  while (got < n) {
    int a = c->available();
    if (a > 0) {
      int k = c->read(b + got, min((size_t)a, n - got));
      if (k > 0) { got += k; t0 = millis(); continue; }
    }
    if (!c->connected() && !c->available()) return false;
    if (millis() - t0 >= ms) return false;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  return true;
}

// ---------------- what the UI sees ----------------
struct LogQso {                  // one contact, as the log has it (the fields the display shows)
  int id;                        // jeSDR's id for it (edit / delete); 0 = a new one
  char call[14], date[9], time[7], band[8], mode[10], sub[10], freq[12];
  char rstS[8], rstR[8], name[24], qth[28], grid[10], comment[48], sig[8], sigInfo[16];
};

// the classic ESP32 boards have little static RAM to spare: a shorter page and worked cache
#if defined(CONFIG_IDF_TARGET_ESP32)
const int LOG_PAGE = 8, WORKED_N = 24;
#else
const int LOG_PAGE = 10, WORKED_N = 64;
#endif

LogQso logItems[LOG_PAGE];
volatile int logItemsN = 0, logTotal = -1, logAll = 0, logOffset = 0;
char logQuery[14] = "";          // the call filter of the list
volatile bool logListDirty = false;   // a new page arrived: redraw the list
volatile bool logChanged = false;     // jeSDR's log changed (here or elsewhere): the list is stale
char logStatus[64] = "";              // the last result or error, for the form and the list
volatile bool logStatusDirty = false;
volatile int logSavedId = 0;          // the id of the contact just added (0 none)
char logToast[48] = "";               // "Logged K1ABC" (jeSDR's FT8 logged a contact), with logToastAt
uint32_t logToastAt = 0;

// worked before: a small cache of lookups
struct WorkedRec {
  char call[12];
  int8_t state;                  // -1 asked, 0 never worked, 1 worked
  uint16_t bands;                // bit per BANDS[] entry worked on
  uint8_t count;
  char modes[24];                // "FT8 SSB CW"
  char last[12];                 // date of the last contact "2026-11-02"
  uint32_t at;                   // millis() when filled in
};
WorkedRec worked[WORKED_N];
volatile bool workedDirty = false;    // a lookup came back: redraw the marks

// ---------------- the job queue (UI -> logbook task) ----------------
enum LogJobKind : uint8_t { LJ_ADD, LJ_UPDATE, LJ_DELETE, LJ_LIST, LJ_LOOKUP };
struct LogJob { LogJobKind kind; int id; String json; char call[12]; };
const int LOG_JOBS = 24;
LogJob logJobs[LOG_JOBS];
volatile int logJobHead = 0, logJobTail = 0;
portMUX_TYPE logMux = portMUX_INITIALIZER_UNLOCKED;
TaskHandle_t logTaskH = nullptr;
volatile bool logBusy = false;        // a request is on its way
uint32_t logDownAt = 0;               // when jeSDR's logbook last couldn't be reached (0 reachable)

bool logQueue(LogJobKind k, const String& json, int id = 0, const char* call = "") {
  bool ok = false;
  portENTER_CRITICAL(&logMux);
  int nx = (logJobHead + 1) % LOG_JOBS;
  if (nx != logJobTail) {
    logJobs[logJobHead].kind = k;
    logJobs[logJobHead].id = id;
    strlcpy(logJobs[logJobHead].call, call, sizeof logJobs[0].call);
    ok = true;
  }
  portEXIT_CRITICAL(&logMux);
  if (!ok) return false;
  logJobs[logJobHead].json = json;               // only this thread writes the head slot
  portENTER_CRITICAL(&logMux);
  logJobHead = (logJobHead + 1) % LOG_JOBS;
  portEXIT_CRITICAL(&logMux);
  if (logTaskH) xTaskNotifyGive(logTaskH);
  return true;
}

// ---------------- JSON helpers ----------------
// a JSON string with " and \ escaped
String jq(const char* s) {
  String o = "\"";
  for (const char* p = s; *p; p++) {
    if (*p == '"' || *p == '\\') { o += '\\'; o += *p; }
    else if ((uint8_t)*p < 0x20) o += ' ';
    else o += *p;
  }
  return o + "\"";
}
// the end of the JSON value that starts at s[i] (an object, array, string or bare word)
int jsonEnd(const String& s, int i) {
  int n = s.length();
  if (i >= n) return n;
  char c0 = s[i];
  if (c0 == '"') { for (int k = i + 1; k < n; k++) { if (s[k] == '\\') k++; else if (s[k] == '"') return k + 1; } return n; }
  if (c0 == '{' || c0 == '[') {
    int depth = 0;
    for (int k = i; k < n; k++) {
      char c = s[k];
      if (c == '"') { k = jsonEnd(s, k) - 1; continue; }
      if (c == '{' || c == '[') depth++;
      else if ((c == '}' || c == ']') && --depth == 0) return k + 1;
    }
    return n;
  }
  int k = i;
  while (k < n && s[k] != ',' && s[k] != '}' && s[k] != ']') k++;
  return k;
}
// where the value of "key" starts in s[from..to) (top level of that object only); -1 if absent
int jsonFind(const String& s, const char* key, int from = 0, int to = -1) {
  if (to < 0) to = s.length();
  int depth = 0;
  String pat = String("\"") + key + "\"";
  for (int k = from; k < to; k++) {
    char c = s[k];
    if (c == '{' || c == '[') { depth++; continue; }
    if (c == '}' || c == ']') { depth--; continue; }
    if (c != '"') continue;
    if (depth == 1 && s.startsWith(pat, k)) {
      int v = k + pat.length();
      while (v < to && (s[v] == ' ' || s[v] == ':')) v++;
      return v;
    }
    k = jsonEnd(s, k) - 1;                        // skip over the string
  }
  return -1;
}
// a string value, unescaped (\uXXXX above 0x7F becomes '?'); "" if absent
void jsonStr(const String& s, const char* key, char* out, size_t cap, int from = 0, int to = -1) {
  out[0] = 0;
  int v = jsonFind(s, key, from, to);
  if (v < 0 || v >= (int)s.length() || s[v] != '"') return;
  size_t o = 0;
  for (int k = v + 1; k < (int)s.length() && s[k] != '"' && o + 1 < cap; k++) {
    char c = s[k];
    if (c == '\\' && k + 1 < (int)s.length()) {
      char e = s[++k];
      if (e == 'u') { c = '?'; k += 4; }
      else c = e == 'n' || e == 't' ? ' ' : e;
    }
    out[o++] = c;
  }
  out[o] = 0;
}
// a text value as typed: \n kept as a new line, \uXXXX below 0x80 as that character
void jsonText(const String& s, const char* key, char* out, size_t cap, int from = 0, int to = -1) {
  out[0] = 0;
  int v = jsonFind(s, key, from, to);
  if (v < 0 || v >= (int)s.length() || s[v] != '"') return;
  size_t o = 0;
  for (int k = v + 1; k < (int)s.length() && s[k] != '"' && o + 1 < cap; k++) {
    char c = s[k];
    if (c == '\\' && k + 1 < (int)s.length()) {
      char e = s[++k];
      if (e == 'u' && k + 4 < (int)s.length()) {
        long u = strtol(s.substring(k + 1, k + 5).c_str(), nullptr, 16);
        c = u >= 32 && u < 127 ? (char)u : '?';
        k += 4;
      } else c = e == 'n' ? '\n' : (e == 't' ? ' ' : e);
    }
    out[o++] = c;
  }
  out[o] = 0;
}
long jsonInt(const String& s, const char* key, long dflt, int from = 0, int to = -1) {
  int v = jsonFind(s, key, from, to);
  if (v < 0) return dflt;
  return strtol(s.c_str() + v, nullptr, 10);
}

// a contact from {"id":n,"f":{FIELD:value,...}}
void logParseQso(const String& s, int from, int to, LogQso& q) {
  memset(&q, 0, sizeof q);
  q.id = (int)jsonInt(s, "id", 0, from, to);
  int f = jsonFind(s, "f", from, to);
  if (f < 0) return;
  int fe = jsonEnd(s, f);
  jsonStr(s, "CALL", q.call, sizeof q.call, f, fe);
  jsonStr(s, "QSO_DATE", q.date, sizeof q.date, f, fe);
  jsonStr(s, "TIME_ON", q.time, sizeof q.time, f, fe);
  jsonStr(s, "BAND", q.band, sizeof q.band, f, fe);
  jsonStr(s, "MODE", q.mode, sizeof q.mode, f, fe);
  jsonStr(s, "SUBMODE", q.sub, sizeof q.sub, f, fe);
  jsonStr(s, "FREQ", q.freq, sizeof q.freq, f, fe);
  jsonStr(s, "RST_SENT", q.rstS, sizeof q.rstS, f, fe);
  jsonStr(s, "RST_RCVD", q.rstR, sizeof q.rstR, f, fe);
  jsonStr(s, "NAME", q.name, sizeof q.name, f, fe);
  jsonStr(s, "QTH", q.qth, sizeof q.qth, f, fe);
  jsonStr(s, "GRIDSQUARE", q.grid, sizeof q.grid, f, fe);
  jsonStr(s, "COMMENT", q.comment, sizeof q.comment, f, fe);
  jsonStr(s, "SIG", q.sig, sizeof q.sig, f, fe);
  jsonStr(s, "SIG_INFO", q.sigInfo, sizeof q.sigInfo, f, fe);
  if (!q.sigInfo[0]) {                            // older logs: POTA_REF / SOTA_REF / WWFF_REF
    jsonStr(s, "POTA_REF", q.sigInfo, sizeof q.sigInfo, f, fe);
    if (q.sigInfo[0]) strcpy(q.sig, "POTA");
  }
  if (!q.sigInfo[0]) { jsonStr(s, "SOTA_REF", q.sigInfo, sizeof q.sigInfo, f, fe); if (q.sigInfo[0]) strcpy(q.sig, "SOTA"); }
}

// ---------------- jeSDR's digital modes, as its own screen sees them (the Tab5's layouts) ----------------
// RTTY and PSK text (received and sent), JTTY lines, JS8 band activity and messages, and the
// FT8 transmitter's state: from the events jeSDR sends every screen over its WebSocket.
#if defined(UI_TAB5)
const int DG_TEXT = 6000;
struct DgStream { char c[DG_TEXT]; uint8_t tx[DG_TEXT]; uint32_t n; };   // a ring of characters
DgStream dgRtty, dgPsk;
struct JtLine { int hz; char text[100]; bool done, tx; };
const int JT_N = 24;
JtLine jtLines[JT_N];
int jtN = 0;
struct Js8Band { int id, off, snr; char text[100]; bool done; uint32_t at; };
const int JB_N = 24;
Js8Band jsBand[JB_N];
struct Js8Msg { char from[12], to[12], text[120]; int snr; bool me, tx; };
const int JM_N = 24;
Js8Msg jsMsg[JM_N];
int jsMsgN = 0;
char js8Note[64] = "";
// FT8: jeSDR's transmitter (state frames twice a second) and its notes
struct { bool txen, busy, txodd; int txhz; char dx[12], dxgrid[8], cur[40], note[48]; uint32_t noteAt, at; } ft8St;

// The country and worked-before state jeSDR sends with each FT8 decode ("ft8" events), by call,
// for the FTx panel's country column. In PSRAM, allocated on the first decode (never at start-up).
struct FtCty { char call[12], cty[22]; int8_t wb; };
const int FT_CTY_N = 64;
FtCty* ftCty = nullptr;
int ftCtyNext = 0;
const FtCty* ftCtyFind(const char* call) {
  if (!ftCty || !call[0]) return nullptr;
  for (int i = 0; i < FT_CTY_N; i++) if (ftCty[i].call[0] && !strcasecmp(ftCty[i].call, call)) return &ftCty[i];
  return nullptr;
}
void ftCtyPut(const char* call, const char* cty, int wb) {
  if (!call[0]) return;
  if (!ftCty) {
    ftCty = (FtCty*)heap_caps_calloc(FT_CTY_N, sizeof(FtCty), MALLOC_CAP_SPIRAM);
    if (!ftCty) ftCty = (FtCty*)calloc(FT_CTY_N, sizeof(FtCty));
    if (!ftCty) return;
  }
  FtCty* e = (FtCty*)ftCtyFind(call);
  if (!e) { e = &ftCty[ftCtyNext]; ftCtyNext = (ftCtyNext + 1) % FT_CTY_N; strlcpy(e->call, call, sizeof e->call); }
  if (cty[0]) strlcpy(e->cty, cty, sizeof e->cty);
  e->wb = (int8_t)wb;
}
struct { bool busy; int queued, hz; } rttySt, pskSt, jttySt;
volatile uint32_t dgGen = 0;                   // bumped when anything above changed
volatile bool dgLinked = false;                // the WebSocket is open (the panels' "live" mark)

void dgPut(DgStream& d, const char* t, bool tx) {
  for (const char* p = t; *p; p++) { d.c[d.n % DG_TEXT] = *p; d.tx[d.n % DG_TEXT] = tx; d.n++; }
}
void dgEvent(const String& f, const char* t) {
  static char buf[1300];
  if (!strcmp(t, "rtty") || !strcmp(t, "psk")) {
    jsonText(f, "text", buf, sizeof buf);
    dgPut(t[0] == 'r' ? dgRtty : dgPsk, buf, jsonInt(f, "tx", 0) != 0);
  } else if (!strcmp(t, "rtty_clear")) dgRtty.n = 0;
  else if (!strcmp(t, "psk_clear")) dgPsk.n = 0;
  else if (!strcmp(t, "jtty_clear")) jtN = 0;
  else if (!strcmp(t, "jtty")) {                 // a line, sent again as it grows until done
    int hz = (int)jsonInt(f, "hz", 0);
    bool tx = jsonInt(f, "tx", 0) != 0;
    JtLine* l = nullptr;
    for (int i = jtN - 1; i >= 0 && i >= jtN - 8; i--)
      if (!jtLines[i].done && jtLines[i].tx == tx && abs(jtLines[i].hz - hz) < 30) { l = &jtLines[i]; break; }
    if (!l) {
      if (jtN == JT_N) { memmove(jtLines, jtLines + 1, sizeof(JtLine) * (JT_N - 1)); jtN--; }
      l = &jtLines[jtN++];
    }
    l->hz = hz; l->tx = tx; l->done = jsonInt(f, "done", 0) != 0;
    jsonText(f, "text", l->text, sizeof l->text);
  } else if (!strcmp(t, "js8")) {
    char k[8];
    jsonStr(f, "k", k, sizeof k);
    if (!strcmp(k, "band")) {
      int id = (int)jsonInt(f, "id", 0), slot = -1, oldest = 0;
      for (int i = 0; i < JB_N; i++) {
        if (jsBand[i].at && jsBand[i].id == id) { slot = i; break; }
        if (jsBand[i].at < jsBand[oldest].at) oldest = i;
      }
      Js8Band& b = jsBand[slot >= 0 ? slot : oldest];
      b.id = id; b.off = (int)jsonInt(f, "off", 0); b.snr = (int)jsonInt(f, "snr", 0);
      b.done = jsonInt(f, "done", 0) != 0; b.at = millis();
      jsonText(f, "text", b.text, sizeof b.text);
    } else if (!strcmp(k, "msg")) {
      if (jsMsgN == JM_N) { memmove(jsMsg, jsMsg + 1, sizeof(Js8Msg) * (JM_N - 1)); jsMsgN--; }
      Js8Msg& m = jsMsg[jsMsgN++];
      jsonStr(f, "from", m.from, sizeof m.from);
      jsonStr(f, "to", m.to, sizeof m.to);
      jsonText(f, "text", m.text, sizeof m.text);
      m.snr = (int)jsonInt(f, "snr", 0); m.me = jsonInt(f, "me", 0) != 0; m.tx = jsonInt(f, "tx", 0) != 0;
    } else if (!strcmp(k, "clear")) {
      if (jsonInt(f, "band", 1)) memset(jsBand, 0, sizeof jsBand);
      if (jsonInt(f, "msgs", 1)) jsMsgN = 0;
    } else if (!strcmp(k, "err") || !strcmp(k, "info")) jsonStr(f, "text", js8Note, sizeof js8Note);
    else return;
  } else if (!strcmp(t, "ft8")) {               // a decode: keep its country and worked-before state
    char from[12], cty[22];
    jsonStr(f, "from", from, sizeof from);
    jsonStr(f, "cty", cty, sizeof cty);
    ftCtyPut(from, cty, (int)jsonInt(f, "wb", -1));
    return;                                       // the list itself comes from the UDP decodes
  } else if (!strcmp(t, "ft8_tx")) {
    jsonStr(f, "text", ft8St.cur, sizeof ft8St.cur);
    ft8St.busy = true;
    ft8St.note[0] = 0;
  } else if (!strcmp(t, "ft8_txoff")) {
    char why[32];
    jsonStr(f, "why", why, sizeof why);
    ft8St.busy = false;
    ft8St.txen = false;
    snprintf(ft8St.note, sizeof ft8St.note, "TX off: %s", why);
    ft8St.noteAt = millis();
  } else if (!strcmp(t, "state")) {              // jeSDR's whole state: just the digital parts
    if (millis() - ft8St.at < 400) return;
    ft8St.at = millis();
    int d = f.indexOf("\"digi\":{");
    if (d < 0) return;
    auto obj = [&](const char* name, int& a, int& b) -> bool {
      String key = String("\"") + name + "\":{";
      a = f.indexOf(key, d);
      if (a < 0) return false;
      a += key.length() - 1;
      b = jsonEnd(f, a);
      return true;
    };
    // jeSDR sends its state on every change anywhere (meters, settings...): redraw the panels only
    // when the digital parts shown here actually changed
    auto snap = [&](char* o, size_t n) {
      snprintf(o, n, "%d%d%d%d|%s|%s|%s|%d%d%d|%d%d%d|%d%d%d", ft8St.txen, ft8St.busy, ft8St.txodd, ft8St.txhz, ft8St.dx,
               ft8St.dxgrid, ft8St.cur, rttySt.busy, rttySt.queued, rttySt.hz, pskSt.busy, pskSt.queued,
               pskSt.hz, jttySt.busy, jttySt.queued, jttySt.hz);
    };
    char before[160], after[160];
    snap(before, sizeof before);
    int a, b;
    if (obj("ft8", a, b)) {
      ft8St.txen = jsonInt(f, "txen", 0, a, b) != 0;
      ft8St.busy = jsonInt(f, "busy", 0, a, b) != 0;
      ft8St.txhz = (int)jsonInt(f, "txhz", 0, a, b);
      ft8St.txodd = jsonInt(f, "txodd", 0, a, b) != 0;
      jsonStr(f, "dx", ft8St.dx, sizeof ft8St.dx, a, b);
      jsonStr(f, "dxgrid", ft8St.dxgrid, sizeof ft8St.dxgrid, a, b);
      jsonStr(f, "cur", ft8St.cur, sizeof ft8St.cur, a, b);
    }
    auto modem = [&](const char* name, decltype(rttySt)& m) {
      if (!obj(name, a, b)) return;
      m.busy = jsonInt(f, "busy", 0, a, b) != 0;
      m.queued = (int)jsonInt(f, "queued", 0, a, b);
      m.hz = (int)jsonInt(f, "hz", m.hz, a, b);
    };
    modem("rtty", rttySt);
    modem("psk", pskSt);
    modem("jtty", jttySt);
    snap(after, sizeof after);
    if (!strcmp(before, after)) return;
  } else return;
  dgGen++;
}
#endif

// ---------------- what the UI calls ----------------
// The display's mode as ADIF: MODE and SUBMODE.
void adifMode(const char* m, const char*& mode, const char*& sub) {
  sub = "";
  if (!strcmp(m, "USB") || !strcmp(m, "LSB")) { mode = "SSB"; sub = m; }
  else if (!strcmp(m, "CW") || !strcmp(m, "CWR")) mode = "CW";
  else if (!strcmp(m, "FT4") || !strcmp(m, "FT2")) { mode = "MFSK"; sub = m; }
  else if (!strcmp(m, "JS8")) { mode = "MFSK"; sub = "JS8"; }
  else if (!strcmp(m, "PSK")) { mode = "PSK"; sub = "PSK31"; }
  else if (!strcmp(m, "RADE")) { mode = "DIGITALVOICE"; sub = "FREEDV"; }
  else mode = m;                                  // FT8, RTTY, AM, FM, JTTY, DIGI
}

// A starting signal report for a contact in mode m.
const char* defaultRst(const char* m) {
  if (!strcmp(m, "CW") || !strcmp(m, "CWR") || !strcmp(m, "RTTY") || !strcmp(m, "PSK") || !strcmp(m, "JTTY")) return "599";
  if (!strcmp(m, "FT8") || !strcmp(m, "FT4") || !strcmp(m, "FT2") || !strcmp(m, "JS8")) return "-10";
  return "59";
}

// Add (q.id == 0) or save changes to (q.id) a contact. A new one gets the dial frequency and the
// mode from the radio when q.freq / q.mode are empty; date, time and band come from jeSDR.
bool logSave(const LogQso& q) {
  if (!q.call[0]) { strlcpy(logStatus, "A contact needs a call sign", sizeof logStatus); logStatusDirty = true; return false; }
  String f = "{";
  auto add = [&](const char* k, const char* v, bool keepEmpty) {
    if (!v[0] && !keepEmpty) return;
    if (f.length() > 1) f += ',';
    f += String("\"") + k + "\":" + jq(v);
  };
  bool edit = q.id > 0;                           // an edit sends every field: "" removes one
  add("CALL", q.call, true);
  if (!edit) {
    char fr[16];
    if (q.freq[0]) strlcpy(fr, q.freq, sizeof fr); else snprintf(fr, sizeof fr, "%.6f", rig.freq / 1e6);
    add("FREQ", fr, false);
    const char *m = q.mode, *sm = q.sub;
    if (!q.mode[0]) adifMode(curMode(), m, sm);
    add("MODE", m, false);
    add("SUBMODE", sm, false);
  }
  add("RST_SENT", q.rstS, edit);
  add("RST_RCVD", q.rstR, edit);
  add("NAME", q.name, edit);
  add("QTH", q.qth, edit);
  add("GRIDSQUARE", q.grid, edit);
  add("COMMENT", q.comment, edit);
  if (q.sigInfo[0] || edit) {
    add("SIG", q.sigInfo[0] ? (q.sig[0] ? q.sig : "POTA") : "", edit);
    add("SIG_INFO", q.sigInfo, edit);
    if (!edit && !strcmp(q.sig[0] ? q.sig : "POTA", "POTA")) add("POTA_REF", q.sigInfo, false);
    if (!edit && !strcmp(q.sig, "SOTA")) add("SOTA_REF", q.sigInfo, false);
  }
  f += "}";
  String j = edit ? String("{\"t\":\"log_update\",\"id\":") + q.id + ",\"qso\":" + f + "}"
                  : String("{\"t\":\"log_add\",\"qso\":") + f + "}";
  strlcpy(logStatus, edit ? "saving..." : "logging...", sizeof logStatus);
  logStatusDirty = true;
  return logQueue(edit ? LJ_UPDATE : LJ_ADD, j, q.id, q.call);
}

bool logDelete(int id) {
  strlcpy(logStatus, "deleting...", sizeof logStatus);
  logStatusDirty = true;
  return logQueue(LJ_DELETE, String("{\"t\":\"log_delete\",\"id\":") + id + "}", id);
}

// a page of the list: newest first, from offset, filtered by logQuery
bool logList(int offset) {
  if (offset < 0) offset = 0;
  String j = String("{\"t\":\"log_list\",\"q\":") + jq(logQuery) + ",\"offset\":" + offset + ",\"limit\":" + LOG_PAGE + "}";
  return logQueue(LJ_LIST, j, offset);
}

int bandIndexOf(const char* name) {               // "20m" / "20M" -> its BANDS[] index, -1 none
  for (int i = 0; i < NBANDS; i++) if (!strcasecmp(BANDS[i].name, name)) return i;
  return -1;
}

// Worked before? -1 not known yet (asked for), 0 never, 1 worked, 2 worked on this band.
// The answer comes back by itself (workedDirty).
int workedState(const char* call, int band = -1) {
  if (!call || strlen(call) < 3 || strchr(call, '<') || !strcmp(call, "CQ")) return -1;
  char c[12];
  strlcpy(c, call, sizeof c);
  for (char* p = c; *p; p++) *p = toupper((unsigned char)*p);
  int oldest = 0;
  for (int i = 0; i < WORKED_N; i++) {
    if (!strcmp(worked[i].call, c)) {
      if (worked[i].state < 0) return -1;
      if (worked[i].state == 0) return 0;
      return band >= 0 && (worked[i].bands & (1 << band)) ? 2 : 1;
    }
    if (worked[i].at < worked[oldest].at) oldest = i;
  }
  if (logDownAt && millis() - logDownAt < 30000) return -1;   // jeSDR unreachable: ask later
  WorkedRec& w = worked[oldest];                  // ask, in the oldest slot
  memset(&w, 0, sizeof w);
  strlcpy(w.call, c, sizeof w.call);
  w.state = -1;
  w.at = millis();
  logQueue(LJ_LOOKUP, String("{\"t\":\"log_lookup\",\"call\":") + jq(c) + "}", 0, c);
  return -1;
}
const WorkedRec* workedRec(const char* call) {
  for (int i = 0; i < WORKED_N; i++) if (worked[i].call[0] && !strcasecmp(worked[i].call, call)) return &worked[i];
  return nullptr;
}
void workedForget() {                             // the log changed: ask again when shown
  for (int i = 0; i < WORKED_N; i++) if (worked[i].state >= 0) worked[i].at = 0, worked[i].call[0] = 0;
}

// ---------------- the logbook task: a WebSocket to jeSDR ----------------
namespace jl {
WiFiClientSecure sec;
WiFiClient plain;
Client* c = nullptr;
bool up = false, usingTls = false;
char cookie[80] = "";
uint32_t lastUse = 0;

int readHead(String* setCookie, String* location) {
  String st = netReadLine(c, 5000);
  int sp = st.indexOf(' ');
  int code = sp > 0 ? st.substring(sp + 1).toInt() : -1;
  for (int k = 0; k < 40; k++) {
    String h = netReadLine(c, 3000);
    h.trim();
    if (!h.length()) break;
    if (setCookie && h.startsWith("Set-Cookie:")) {
      int a = h.indexOf("jesdr_auth=");
      if (a >= 0) { int e = h.indexOf(';', a); *setCookie = h.substring(a, e < 0 ? h.length() : e); }
    }
    if (location && h.startsWith("Location:")) *location = h.substring(9);
  }
  return code;
}

bool openTo(bool tls) {
  if (c) c->stop();
  c = tls ? (Client*)&sec : (Client*)&plain;
  sec.setInsecure();                              // jeSDR makes its own certificate
  sec.setTimeout(8000);                           // milliseconds
  return c->connect(tciHost, tls ? 8443 : 8080);
}

void setStatus(const char* s) { strlcpy(logStatus, s, sizeof logStatus); logStatusDirty = true; }

bool login(bool tls) {
  if (!S.webPass.length()) { setStatus("jeSDR asks for its web password: set it on the web page"); return false; }
  if (!openTo(tls)) return false;
  String body = "password=";
  for (unsigned i = 0; i < S.webPass.length(); i++) {
    char ch = S.webPass[i];
    if (isalnum((unsigned char)ch)) body += ch;
    else { char e[4]; snprintf(e, sizeof e, "%%%02X", (uint8_t)ch); body += e; }
  }
  c->print(String("POST /login HTTP/1.1\r\nHost: ") + tciHost + "\r\nContent-Type: application/x-www-form-urlencoded\r\n"
           "Content-Length: " + body.length() + "\r\nConnection: close\r\n\r\n" + body);
  String ck, loc;
  readHead(&ck, &loc);
  c->stop();
  if (ck.length() && loc.indexOf("bad") < 0 && loc.indexOf("wait") < 0) { strlcpy(cookie, ck.c_str(), sizeof cookie); return true; }
  setStatus(loc.indexOf("wait") >= 0 ? "jeSDR locked out sign-ins for a while" : "jeSDR refused the web password");
  return false;
}

void sendFrame(uint8_t opcode, const uint8_t* d, size_t n) {
  uint8_t h[14];
  int hl = 0;
  h[hl++] = 0x80 | opcode;
  if (n < 126) h[hl++] = 0x80 | (uint8_t)n;
  else { h[hl++] = 0x80 | 126; h[hl++] = (uint8_t)(n >> 8); h[hl++] = (uint8_t)n; }
  uint32_t m = esp_random();
  uint8_t key[4] = {(uint8_t)m, (uint8_t)(m >> 8), (uint8_t)(m >> 16), (uint8_t)(m >> 24)};
  memcpy(h + hl, key, 4);
  hl += 4;
  uint8_t* buf = (uint8_t*)malloc(hl + n);
  if (!buf) return;
  memcpy(buf, h, hl);
  for (size_t i = 0; i < n; i++) buf[hl + i] = d[i] ^ key[i & 3];
  c->write(buf, hl + n);
  free(buf);
}
void sendText(const String& t) { sendFrame(0x1, (const uint8_t*)t.c_str(), t.length()); }

// HTTPS room on a board without PSRAM: one TLS session at a time (the spot feeds use one too), and
// on the classic ESP32 the screen lends its frequency and meter sprites while it runs (tlsBegin()).
bool tlsHeld = false;
bool takeTls() {
  if (psramFound()) return true;
  uint32_t t0 = millis();
  for (;;) {
    if (lowMem() ? tlsBegin("logbook") : tlsTryLock(0)) { tlsHeld = true; return true; }
    if (millis() - t0 > 10000) return false;
    vTaskDelay(pdMS_TO_TICKS(250));
  }
}
void giveTls() {
  if (!tlsHeld) return;
  tlsHeld = false;
  if (lowMem()) tlsEnd(); else tlsUnlock();
}

void close() {
  if (c) c->stop();
  up = false;
#if defined(UI_TAB5)
  dgLinked = false;
  dgGen++;
#endif
  usingTls = false;
  giveTls();
}

// allowTls false: only jeSDR's plain HTTP port (a small board listening for FT8 contacts in the
// background shouldn't hold its one TLS connection). With HTTPS on, jeSDR's plain port only
// redirects, so the logbook itself goes over HTTPS.
bool connect(bool allowTls = true) {
  if (!tciHost[0] || WiFi.status() != WL_CONNECTED) { setStatus("not connected to jeSDR"); return false; }
  if (allowTls && !takeTls()) {
    setStatus(lowMem() ? "not enough free memory for HTTPS right now, try again" : "busy, try again");
    logDownAt = millis() | 1;
    return false;
  }
  for (int attempt = 0; attempt < 2; attempt++) {
    bool tls = allowTls;
    if (!tls || !openTo(true)) { tls = false; if (!openTo(false)) break; }
    c->print(String("GET /ws HTTP/1.1\r\nHost: ") + tciHost + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n" +
             (cookie[0] ? String("Cookie: ") + cookie + "\r\n" : String()) + "\r\n");
    int code = readHead(nullptr, nullptr);
    if (code == 101) {
      up = true;
      usingTls = tls;
      if (!tls) giveTls();
      sendText("fps 1");                          // one small spectrum frame a second
      sendText("spec 3000 0");
#if defined(UI_TAB5)
      sendText("digi hist");                     // the digital modes' text so far (the Tab5's panels)
      if (!strcmp(curMode(), "JS8")) sendText("js8 hist");
      dgLinked = true;
      dgGen++;
#endif
      logDownAt = 0;
      Serial.printf("[log] connected to jeSDR's logbook (%s)\n", tls ? "HTTPS" : "HTTP");
      return true;
    }
    c->stop();
    Serial.printf("[log] jeSDR answered %d over %s\n", code, tls ? "HTTPS" : "HTTP");
    if (code == 401 && attempt == 0 && login(tls)) continue;
    char t[64];
    if (code == 401) break;                       // login() said why
    if (code < 0) snprintf(t, sizeof t, "no answer from jeSDR's web interface");
    else if (code >= 300 && code < 400) snprintf(t, sizeof t, "jeSDR wants HTTPS, which didn't connect");
    else snprintf(t, sizeof t, "jeSDR answered %d", code);
    setStatus(t);
    break;
  }
  giveTls();
  logDownAt = millis() | 1;
  if (!logStatus[0] || !strcmp(logStatus, "logging...") || !strcmp(logStatus, "saving...")) setStatus("can't reach jeSDR's logbook");
  return false;
}

// One text frame (up to 48 KB; bigger ones and binary frames are skipped). Answers pings.
// Returns 1 with a text frame in out, 0 nothing yet within waitMs, -1 the connection is gone.
int readFrame(String& out, uint32_t waitMs) {
  uint32_t t0 = millis();
  while (!c->available()) {
    if (!c->connected()) return -1;
    if (millis() - t0 >= waitMs) return 0;
    delay(5);
  }
  uint8_t h[2];
  if (!netReadExact(c, h, 2, 5000)) return -1;
  uint8_t op = h[0] & 0x0F;
  uint64_t len = h[1] & 0x7F;
  if (len == 126) { uint8_t e[2]; if (!netReadExact(c, e, 2, 5000)) return -1; len = ((uint64_t)e[0] << 8) | e[1]; }
  else if (len == 127) { uint8_t e[8]; if (!netReadExact(c, e, 8, 5000)) return -1; len = 0; for (int k = 0; k < 8; k++) len = (len << 8) | e[k]; }
  bool keep = ((op == 0x1 || op == 0x0) && len <= 48 * 1024) || (op == 0x9 && len <= 125);
  String s;
  if (keep) s.reserve((size_t)len + 1);
  uint8_t buf[256];
  uint64_t left = len;
  while (left) {
    size_t n = left < sizeof buf ? (size_t)left : sizeof buf;
    if (!netReadExact(c, buf, n, 5000)) return -1;
    if (keep) s.concat((const char*)buf, n);
    left -= n;
  }
  if (op == 0x9) { sendFrame(0xA, (const uint8_t*)s.c_str(), s.length()); return 0; }   // ping: pong
  if (op == 0x8) return -1;                       // close
  if (!keep) return 0;
  out = s;
  return 1;
}

// jeSDR's notices: a changed log, an FT8 contact it logged
void notice(const String& f) {
  char t[20];
  jsonStr(f, "t", t, sizeof t);
#if defined(UI_TAB5)
  dgEvent(f, t);
#endif
  if (!strcmp(t, "log_changed")) { logChanged = true; workedForget(); workedDirty = true; }
  else if (!strcmp(t, "ft8_logged")) {
    char call[14];
    jsonStr(f, "call", call, sizeof call);
    snprintf(logToast, sizeof logToast, "Logged %s", call);
    logToastAt = millis();
    Serial.printf("[log] jeSDR logged %s\n", call);
  }
}

void lookupReply(const String& f, const char* call) {
  WorkedRec* w = nullptr;
  for (int i = 0; i < WORKED_N; i++) if (!strcasecmp(worked[i].call, call)) { w = &worked[i]; break; }
  if (!w) return;
  int cnt = (int)jsonInt(f, "count", 0);
  w->count = (uint8_t)min(cnt, 255);
  w->state = cnt > 0 ? 1 : 0;
  w->bands = 0;
  w->modes[0] = 0;
  int b = jsonFind(f, "bands");
  if (b >= 0) {
    int e = jsonEnd(f, b);
    for (int k = b; k < e; k++) {
      if (f[k] != '"') continue;
      int ke = jsonEnd(f, k);
      int bi = bandIndexOf(f.substring(k + 1, ke - 1).c_str());
      if (bi >= 0) w->bands |= 1 << bi;
      k = ke - 1;
    }
  }
  int m = jsonFind(f, "modes");
  if (m >= 0) {
    int e = jsonEnd(f, m);
    for (int k = m; k < e; k++) {
      if (f[k] != '"') continue;
      int ke = jsonEnd(f, k);
      String md = f.substring(k + 1, ke - 1);
      if (strlen(w->modes) + md.length() + 2 < sizeof w->modes) { if (w->modes[0]) strcat(w->modes, " "); strcat(w->modes, md.c_str()); }
      k = ke - 1;
    }
  }
  w->last[0] = 0;
  int l = jsonFind(f, "last");
  if (l >= 0 && f[l] == '{') {
    LogQso q;
    logParseQso(f, l, jsonEnd(f, l), q);
    if (strlen(q.date) == 8) snprintf(w->last, sizeof w->last, "%.4s-%.2s-%.2s", q.date, q.date + 4, q.date + 6);
  }
  w->at = millis();
  workedDirty = true;
}

void listReply(const String& f) {
  logTotal = (int)jsonInt(f, "total", 0);
  logAll = (int)jsonInt(f, "all", 0);
  logOffset = (int)jsonInt(f, "offset", 0);
  int it = jsonFind(f, "items");
  int n = 0;
  if (it >= 0 && f[it] == '[') {
    int e = jsonEnd(f, it);
    for (int k = it + 1; k < e && n < LOG_PAGE; k++) {
      if (f[k] != '{') continue;
      int ke = jsonEnd(f, k);
      logParseQso(f, k, ke, logItems[n++]);
      k = ke - 1;
    }
  }
  logItemsN = n;
  logListDirty = true;
}

// Send one job and wait for its answer (other frames are notices or skipped).
bool run(LogJob& j) {
  static const char* const WANT[] = {"log_added", "log_updated", "log_deleted", "log_list", "log_lookup"};
  sendText(j.json);
  uint32_t t0 = millis();
  String f;
  while (millis() - t0 < 8000) {
    int r = readFrame(f, 8000 - (millis() - t0));
    if (r < 0) return false;
    if (r == 0) continue;
    char t[20];
    jsonStr(f, "t", t, sizeof t);
    if (!strcmp(t, "log_error")) {
      char m[56];
      jsonStr(f, "msg", m, sizeof m);
      snprintf(logStatus, sizeof logStatus, "jeSDR: %s", m);
      logStatusDirty = true;
      return true;
    }
    if (strcmp(t, WANT[j.kind])) { notice(f); continue; }
    switch (j.kind) {
      case LJ_ADD:
        logSavedId = (int)jsonInt(f, "id", 0);
        snprintf(logStatus, sizeof logStatus, "Logged %s", j.call);
        logStatusDirty = true;
        break;
      case LJ_UPDATE: setStatus("Saved"); break;
      case LJ_DELETE: setStatus("Deleted"); break;
      case LJ_LIST:   listReply(f); break;
      case LJ_LOOKUP: lookupReply(f, j.call); break;
    }
    return true;
  }
  setStatus("jeSDR didn't answer");
  return true;                                    // don't send it again
}

void task(void*) {
  for (;;) {
    bool work = logJobHead != logJobTail;
    if (!work) {
      // In FT8/FT4 the link stays open to hear jeSDR's "logged" notices (a small board only
      // over plain HTTP, keeping its one TLS connection for the spot feeds).
      bool listen = isFtxMode() && rig.online && !DEMO_MODE;
#if defined(UI_TAB5)
      listen = listen || (isDigiTextMode() && rig.online && !DEMO_MODE);   // the digital layouts' text
#endif
      if (up) {                                   // idle: notices, and close after a while
#if defined(UI_TAB5)
        static String histMode;                   // a new digital mode: its text so far
        if (histMode != curMode()) {
          histMode = curMode();
          if (histMode == "JS8") sendText("js8 hist");
          else if (isDigiTextMode()) sendText("digi hist");
        }
#endif
        String f;
        int r = readFrame(f, 200);
        if (r < 0) close();
        else if (r > 0) notice(f);
        uint32_t keep = psramFound() ? 120000 : (lowMem() && usingTls ? 2000 : 15000);
        bool stay = listen && (psramFound() || !usingTls);
        if (up && !stay && millis() - lastUse > keep) close();
      } else {
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
        if (listen && logJobHead == logJobTail && (!logDownAt || millis() - logDownAt > 60000)) {
          char keepStatus[sizeof logStatus];
          strlcpy(keepStatus, logStatus, sizeof keepStatus);
          if (connect(psramFound())) lastUse = millis();
          strlcpy(logStatus, keepStatus, sizeof logStatus);   // a background try says nothing
        }
      }
      continue;
    }
    if (!up && !connect()) {                      // can't reach jeSDR: drop the waiting jobs
      portENTER_CRITICAL(&logMux);
      logJobTail = logJobHead;
      portEXIT_CRITICAL(&logMux);
      for (int i = 0; i < WORKED_N; i++) if (worked[i].state < 0) worked[i].call[0] = 0;
      vTaskDelay(pdMS_TO_TICKS(3000));
      continue;
    }
    LogJob& j = logJobs[logJobTail];
    logBusy = true;
    bool ok = run(j);
    logBusy = false;
    lastUse = millis();
    if (!ok) {                                    // the connection dropped: try once more
      close();
      if (connect()) ok = run(j);
      if (!ok) setStatus("lost the connection to jeSDR");
    }
    j.json = String();
    portENTER_CRITICAL(&logMux);
    logJobTail = (logJobTail + 1) % LOG_JOBS;
    portEXIT_CRITICAL(&logMux);
  }
}
}  // namespace jl

void logBegin() {
  if (logTaskH) return;
  xTaskCreatePinnedToCore(jl::task, "logbook", 8192, nullptr, 1, &logTaskH, 0);   // a TLS handshake needs the room
}
