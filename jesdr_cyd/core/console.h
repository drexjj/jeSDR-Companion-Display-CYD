// jeSDR console client (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// jeSDR console client (TCP 8081), own task on core 0
//
// The console takes one connection at a time, so the task uses short sessions:
// connect, send any queued commands plus "?MODE", read the "MODE <name>" reply,
// hang up. Every ~2 s while the radio is reachable, at once when a command is queued.
// It also adds this display to jeSDR's WSJTX_UDP list (append only) so FT8
// decodes are sent here.
// ============================================================================
const int CON_Q = 6;
char conQ[CON_Q][160];
volatile uint8_t conQHead = 0, conQTail = 0;
volatile bool conRestart = false;
char conHost[64] = RIG_HOST;

void consoleQueue(const char* s) {
  if (DEMO_MODE) return;
  uint8_t n = (conQHead + 1) % CON_Q;
  if (n == conQTail) return;
  strncpy(conQ[conQHead], s, 159);
  conQ[conQHead][159] = 0;
  conQHead = n;
}

// one console session; with `want`, waits for the reply line starting with it
bool consoleExchange(const char* text, const char* want, char* out, int outLen) {
  WiFiClient c;
  if (!c.connect(conHost, CONSOLE_PORT, 800)) return false;
  c.setNoDelay(true);
  c.setTimeout(500);
  String banner = c.readStringUntil('\n');        // "jesdr <version>"
  if (banner.indexOf("in use") >= 0) { c.stop(); return false; }
  c.print(text);
  bool ok = (want == nullptr);
  size_t wl = want ? strlen(want) : 0;
  uint32_t t0 = millis();
  while (want && millis() - t0 < 1200) {
    String l = c.readStringUntil('\n');
    if (!l.length()) break;
    l.trim();
    if (!strncasecmp(l.c_str(), want, wl) && (l.length() == wl || l.charAt(wl) == ' ')) {
      strncpy(out, l.c_str(), outLen - 1);
      out[outLen - 1] = 0;
      ok = true;
      break;
    }
  }
  if (!want) delay(80);                           // let the radio read the commands first
  c.stop();
  return ok;
}

void registerFeed() {
  feedTried = true;
  String me = WiFi.localIP().toString() + ":" + WSJTX_UDP_PORT;
  char line[200];
  if (!consoleExchange("?WSJTX_UDP\n", "WSJTX_UDP", line, sizeof line)) return;
  String list = String(line + 9);
  list.trim();
  if (list.indexOf(me) >= 0) { feedRegistered = true; return; }
  if (list.length()) list += ";";                 // keep everyone else's destinations
  list += me;
  String cmd = "WSJTX_UDP " + list + "\n";
  if (consoleExchange(cmd.c_str(), nullptr, nullptr, 0)) {
    feedRegistered = true;
    Serial.printf("jeSDR WSJTX_UDP is now: %s\n", list.c_str());
  }
}

// ----- macros, loaded from jeSDR's own settings (CWM1-8, RTM1-8, MYCALL, MYGRID) -----
char cwMacro[8][100];
char rtMacro[8][100];
char myCall[16] = "";
char myGrid[10] = "";
volatile bool macroFetch = false;
volatile bool macrosLoaded = false;
volatile bool macroDirty = false;
volatile int conIfPending = -1;   // IF gain waiting to be sent, -1 = none
volatile uint32_t conIfAt = 0;    // last local change (don't let a poll overwrite it)

void initMacroDefaults() {
  // CW: jeSDR's documented defaults. RTTY/PSK: jeSDR's CQ default plus fallbacks
  // used only until the radio's own macros have been read.
  const char* cw[8] = {"CQ|CQ CQ CQ DE {MYCALL} {MYCALL} K", "ANS|{CALL} DE {MYCALL} {MYCALL} K",
                       "RPT|{CALL} TU UR {RST} {RST} 73 DE {MYCALL} K", "TU|{CALL} TU 73 DE {MYCALL} SK",
                       "QRZ|QRZ? DE {MYCALL} K", "AGN|AGN? K", "GRID|{CALL} GRID {MYGRID} {MYGRID} K", "MYCALL|{MYCALL}"};
  const char* rt[8] = {"CQ|CQ CQ CQ DE {MYCALL} {MYCALL} {MYCALL} K", "ANS|{CALL} {CALL} DE {MYCALL} {MYCALL} K",
                       "RPT|{CALL} DE {MYCALL} UR {RST} {RST} K", "TU|{CALL} TU 73 DE {MYCALL} SK",
                       "QRZ|QRZ? DE {MYCALL} K", "AGN|AGN? AGN? K", "TEST|TEST {MYCALL} {MYCALL} TEST",
                       "EXCH|{CALL} {RST} {RST} {MYCALL}"};
  for (int i = 0; i < 8; i++) {
    strncpy(cwMacro[i], cw[i], 99); cwMacro[i][99] = 0;
    strncpy(rtMacro[i], rt[i], 99); rtMacro[i][99] = 0;
  }
}

// Your call and grid are jeSDR's own settings (MYCALL, MYGRID: the log, the macros, FT8, the
// cluster login use them); setting them here sends them to jeSDR through its console.
String cleanCall(const String& in) {
  String v = in; v.trim(); v.toUpperCase();
  String o;
  for (unsigned i = 0; i < v.length() && o.length() < 15; i++) if (isalnum((unsigned char)v[i]) || v[i] == '/') o += v[i];
  return o;
}
String cleanGrid(const String& in) {          // "fn31PR" -> "FN31pr"
  String v = in; v.trim();
  String o;
  for (unsigned i = 0; i < v.length() && o.length() < 8; i++) {
    char c = v[i];
    if (!isalnum((unsigned char)c)) continue;
    int k = o.length();                         // field and square upper case, subsquare lower
    o += (k >= 4 && k < 6) ? (char)tolower((unsigned char)c) : (char)toupper((unsigned char)c);
  }
  return o;
}
bool gridValid(const String& g) {
  if (g.length() != 4 && g.length() != 6 && g.length() != 8) return false;
  for (unsigned i = 0; i < g.length(); i++) {
    char c = toupper((unsigned char)g[i]);
    bool ok = (i < 2) ? (c >= 'A' && c <= 'R') : (i < 4 || i >= 6) ? isdigit((unsigned char)c) : (c >= 'A' && c <= 'X');
    if (!ok) return false;
  }
  return true;
}
void setMyCall(const String& v) {
  String c = cleanCall(v);
  strlcpy(myCall, c.c_str(), sizeof myCall);
  if (S.call != c) { S.call = c; saveSettings(); }   // kept here too: an HPSDR radio has no jeSDR to ask
  consoleQueue((String("MYCALL ") + c).c_str());
  macroDirty = true;
}
void setMyGrid(const String& v) {
  String g = cleanGrid(v);
  strlcpy(myGrid, g.c_str(), sizeof myGrid);
  if (S.grid != g) { S.grid = g; saveSettings(); }
  consoleQueue((String("MYGRID ") + g).c_str());
  macroDirty = true;
}

void fetchMacros() {
  static const char* names[18] = {"CWM1", "CWM2", "CWM3", "CWM4", "CWM5", "CWM6", "CWM7", "CWM8",
                                  "RTM1", "RTM2", "RTM3", "RTM4", "RTM5", "RTM6", "RTM7", "RTM8",
                                  "MYCALL", "MYGRID"};
  WiFiClient c;
  if (!c.connect(conHost, CONSOLE_PORT, 800)) return;
  c.setNoDelay(true);
  c.setTimeout(500);
  String banner = c.readStringUntil('\n');
  if (banner.indexOf("in use") >= 0) { c.stop(); return; }
  String q;
  for (int i = 0; i < 18; i++) { q += "?"; q += names[i]; q += "\n"; }
  c.print(q.c_str());
  int found = 0;
  uint32_t t0 = millis();
  while (found < 18 && millis() - t0 < 2500) {
    String l = c.readStringUntil('\n');
    if (!l.length()) break;
    l.trim();
    for (int i = 0; i < 18; i++) {
      size_t n = strlen(names[i]);
      if (strncasecmp(l.c_str(), names[i], n) || (l.length() != n && l.charAt(n) != ' ')) continue;
      const char* v = l.c_str() + n;
      while (*v == ' ') v++;
      char* dst = i < 8 ? cwMacro[i] : (i < 16 ? rtMacro[i - 8] : (i == 16 ? myCall : myGrid));
      size_t cap = i < 16 ? 100 : (i == 16 ? sizeof myCall : sizeof myGrid);
      if (i < 16 && !*v) break;                   // keep the default for an empty macro
      strncpy(dst, v, cap - 1);
      dst[cap - 1] = 0;
      found++;
      break;
    }
  }
  c.stop();
  if (found) { macrosLoaded = true; macroDirty = true; }
  if (myCall[0] && (S.call != myCall || S.grid != myGrid)) { S.call = myCall; S.grid = myGrid; volSaveAt = millis(); }   // for HPSDR mode
}

// poll session: queued commands, then "?MODE" and "?IF"; false if the console didn't answer
// Supply voltage and current from the radio's INA260 power monitor, when it has one: jeSDR's
// "status" reply then has a line "supply 13.82 V  2.10 A (INA260)". Written by the console task.
volatile float supplyV = 0, supplyA = 0;
volatile bool supplyOk = false, supplyDirty = false;
volatile int cessbSeen = -1;                    // jeSDR's CESSB setting from "?CESSB": 1 on, 0 off

// why the last poll failed: 0 none, 1 no connection, 2 the console was in use (another display or
// a telnet session has it: jeSDR takes one at a time), 3 no MODE line came back
int conFail = 0;
bool consolePoll(const char* text, char* modeLine, int ml, char* ifLine, int il) {
  modeLine[0] = ifLine[0] = 0;
  bool gotSupply = false;
  WiFiClient c;
  conFail = 1;
  if (!c.connect(conHost, CONSOLE_PORT, 800)) return false;
  c.setNoDelay(true);
  c.setTimeout(500);
  String banner = c.readStringUntil('\n');
  if (banner.indexOf("in use") >= 0 || banner.indexOf("busy") >= 0) { c.stop(); conFail = 2; return false; }
  conFail = 3;
  c.print(text);
  uint32_t t0 = millis();
  while (millis() - t0 < 1200 && !(modeLine[0] && ifLine[0])) {
    String l = c.readStringUntil('\n');
    if (!l.length()) break;
    l.trim();
    if (!strncasecmp(l.c_str(), "MODE ", 5)) { strncpy(modeLine, l.c_str(), ml - 1); modeLine[ml - 1] = 0; }
    else if (!strncasecmp(l.c_str(), "IF ", 3)) { strncpy(ifLine, l.c_str(), il - 1); ifLine[il - 1] = 0; }
    else if (!strncasecmp(l.c_str(), "CESSB ", 6)) cessbSeen = strncasecmp(l.c_str() + 6, "ON", 2) == 0 ? 1 : 0;
    else if (!strncasecmp(l.c_str(), "supply ", 7)) {
      float v, a;
      if (sscanf(l.c_str() + 7, "%f V %f A", &v, &a) == 2) {
        if (!supplyOk || (int)(v * 10) != (int)(supplyV * 10) || (int)(a * 10) != (int)(supplyA * 10)) supplyDirty = true;
        supplyV = v;
        supplyA = a;
        gotSupply = true;
      }
    }
  }
  c.stop();
  // "status" comes before "?MODE": with the MODE line and no supply line, there's no INA260
  if (modeLine[0] && gotSupply != supplyOk) { supplyOk = gotSupply; supplyDirty = true; }
  if (modeLine[0]) conFail = 0;
  return modeLine[0] != 0;
}

void consoleTask(void*) {
  uint32_t lastPoll = 0, interval = 0;
  uint32_t okAt = 0;                            // the last poll that worked
  int lastFail = -1;                            // the failure last logged (logged once each time)
  static char carry[900];                       // commands a failed poll didn't deliver: sent next time
  carry[0] = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (conRestart) {
      conRestart = false;
      consoleOk = false;
      feedRegistered = feedTried = false;
      interval = 0;
    }
    if (WiFi.status() != WL_CONNECTED || !rig.online) continue;
    if (macroFetch) { macroFetch = false; fetchMacros(); }
    bool pending = conQTail != conQHead || conIfPending >= 0;
    if (!pending && millis() - lastPoll < interval) continue;
    lastPoll = millis();

    char text[1100];
    int o = snprintf(text, sizeof text, "%s", carry);
    carry[0] = 0;
    while (conQTail != conQHead && o < 900) {
      o += snprintf(text + o, sizeof text - o, "%s\n", conQ[conQTail]);
      conQTail = (conQTail + 1) % CON_Q;
    }
    int ifSet = conIfPending;
    conIfPending = -1;
    if (ifSet >= 0) o += snprintf(text + o, sizeof text - o, "IF %d\n", ifSet);
    int cmdLen = o;                               // the commands, before the poll's own queries
    snprintf(text + o, sizeof text - o, "status\n?CESSB\n?MODE\n?IF\n");   // status: the INA260 supply line
    char line[64], ifl[32];
    if (consolePoll(text, line, sizeof line, ifl, sizeof ifl)) {
      if (ifl[0] && millis() - conIfAt > 2500) {  // "IF 60"
        int v = atoi(ifl + 3);
        Ctl& g = CTL[C_IFG];
        if (!g.known || (int)g.value != v) { g.value = v; g.known = true; ctlTciDirty = true; }
      }
      if (cessbSeen >= 0 && millis() - conFlagAt > 3000) {   // CESSB, unless just switched here
        Ctl& cb = CTL[C_CESSB];
        if (!cb.known || cb.on != (cessbSeen == 1)) { cb.on = cessbSeen == 1; cb.known = true; ctlTciDirty = true; }
      }
      char m[10];
      const char* v = line + 4;
      while (*v == ' ') v++;
      int k = 0;
      while (*v && *v != ' ' && k < 9) m[k++] = toupper(*v++);
      m[k] = 0;
      if (k && modeWant[0]) {                     // the mode just picked: did it hold?
        if (!strcmp(m, modeWant) && millis() - modeWantAt > 6000) modeWant[0] = 0;
        else if (strcmp(m, modeWant)) {
          if (millis() - modeWantAt < 10000 && modeRetries < 3) {
            modeRetries++;
            char cmd[24];
            snprintf(cmd, sizeof cmd, "mode %s", modeWant);
            consoleQueue(cmd);
            Serial.printf("[mode] jeSDR went to %s, asking for %s again\n", m, modeWant);
            interval = 600;                       // check again soon
            strncpy(m, modeWant, sizeof m - 1);   // keep showing the chosen mode meanwhile
          } else modeWant[0] = 0;
        }
      }
      if (k && strcmp(m, jmode)) { strncpy(jmode, m, sizeof jmode - 1); jmodeChanged = true; }
      if (!consoleOk) { consoleOk = true; jmodeChanged = true; }
      okAt = millis();
      lastFail = 0;
      if (!modeWant[0] || interval != 600) interval = 2000;
      if (AUTO_WSJTX_FEED && !feedTried) registerFeed();
    } else {
      // Not delivered: keep the commands for the next try. When the console was only busy (jeSDR
      // takes one connection at a time: another display or a telnet session), try again soon and
      // keep the console controls usable; after 30 s without a good poll, they show n/a.
      if (conFail == 2 && cmdLen > 0 && cmdLen < (int)sizeof carry) { memcpy(carry, text, cmdLen); carry[cmdLen] = 0; }
      if (conFail != lastFail) {
        static const char* const WHY[] = {"", "no connection to port 8081 (is CONSOLE on in jeSDR?)",
                                          "in use by another connection (another display or telnet?)", "no answer to ?MODE"};
        Serial.printf("[console] %s\n", WHY[conFail & 3]);
        lastFail = conFail;
      }
      if (consoleOk && (conFail != 2 || millis() - okAt > 30000)) { consoleOk = false; jmodeChanged = true; }
      interval = conFail == 2 ? 600 + (esp_random() % 900) : 10000;   // busy: soon, at a random moment
    }
  }
}
