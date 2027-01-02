// Spot feeds: POTA, cluster/RBN, PSK Reporter (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Spots: POTA activators (api.pota.app) and a DX cluster or Reverse Beacon Network feed,
// fetched on core 0 and drawn as callsign labels along the top of the spectrum
// ============================================================================
enum { SP_POTA = 0, SP_CLUSTER, SP_RBN };
const int SPOT_MAX = 64;
Spot spots[SPOT_MAX];
portMUX_TYPE spotMux = portMUX_INITIALIZER_UNLOCKED;
char spotStatus[64] = "";
volatile bool spotRestart = false;            // spot settings changed

const char* const CLUSTER_NAME[] = {"Off", "VE7CC", "RBN CW", "RBN digital", "Custom"};
const char* const CLUSTER_HOST[] = {"", "dxc.ve7cc.net:23", "telnet.reversebeacon.net:7000",
                                    "telnet.reversebeacon.net:7001", ""};

String clusterHostPort() { return S.cluster == 4 ? S.clusterHost : String(CLUSTER_HOST[S.cluster]); }

void setSpotStatus(const char* t) {
  strncpy(spotStatus, t, sizeof spotStatus - 1);
  spotStatus[sizeof spotStatus - 1] = 0;
}

// add or refresh a spot; only the stretch of spectrum around the dial is kept
volatile uint32_t spotGen = 0;               // changes whenever the spot list does

void spotAdd(uint32_t hz, const char* call, uint8_t src, uint32_t life, const char* mode, const char* info, uint32_t txHz) {
  if (!hz || !call[0]) return;
  uint32_t dial = rig.freq;
  if (dial && (hz + 300000 < dial || hz > dial + 300000)) return;
  uint32_t now = millis();
  portENTER_CRITICAL(&spotMux);
  int slot = -1;
  for (int i = 0; i < SPOT_MAX && slot < 0; i++)
    if (spots[i].hz && !strcmp(spots[i].call, call) && labs((long)spots[i].hz - (long)hz) < 3000) slot = i;
  for (int i = 0; i < SPOT_MAX && slot < 0; i++)
    if (!spots[i].hz || now - spots[i].ms > spots[i].life) slot = i;
  if (slot < 0) {
    slot = 0;
    for (int i = 1; i < SPOT_MAX; i++) if (spots[i].ms < spots[slot].ms) slot = i;
  }
  Spot& sp = spots[slot];
  // a POTA spot outranks a cluster or RBN spot of the same station (it carries the park)
  if (!(sp.hz && sp.src == SP_POTA && src != SP_POTA && !strcmp(sp.call, call))) sp.src = src;
  sp.hz = hz;
  strncpy(sp.call, call, sizeof sp.call - 1);
  sp.call[sizeof sp.call - 1] = 0;
  sp.ms = now;
  sp.life = life;
  if (mode && *mode) { strncpy(sp.mode, mode, sizeof sp.mode - 1); sp.mode[sizeof sp.mode - 1] = 0; }
  else if (src != SP_POTA || !sp.mode[0]) sp.mode[0] = 0;
  if (info && *info) { strncpy(sp.info, info, sizeof sp.info - 1); sp.info[sizeof sp.info - 1] = 0; }
  else if (src != SP_POTA) sp.info[0] = 0;
  sp.txHz = txHz;
  portEXIT_CRITICAL(&spotMux);
  spotGen++;
}

int spotCount() {
  uint32_t now = millis();
  int n = 0;
  for (auto& sp : spots) if (sp.hz && now - sp.ms <= sp.life) n++;
  return n;
}

void spotsClear(int src) {                   // src < 0: all
  portENTER_CRITICAL(&spotMux);
  for (auto& sp : spots) if (src < 0 || sp.src == src) sp.hz = 0;
  portEXIT_CRITICAL(&spotMux);
  spotGen++;
}

Spot spotScratch[SPOT_MAX];     // the spectrum labels and the spot list take turns with this

int spotSnapshot(Spot* out) {
  uint32_t now = millis();
  int n = 0;
  portENTER_CRITICAL(&spotMux);
  for (auto& sp : spots) if (sp.hz && now - sp.ms <= sp.life) out[n++] = sp;
  portEXIT_CRITICAL(&spotMux);
  return n;
}

// ---- Memory for HTTPS ------------------------------------------------------------------
// A TLS session needs about 45 KB of heap: two 16 KB record buffers plus the handshake.
// The classic ESP32 boards have no PSRAM, and with Wi-Fi, the IQ stream and the screen
// sprites running there isn't that much left. On those boards the frequency and meter
// sprites (about 32 KB) are released while a request runs; those two areas pause for a
// second or two and the waterfall keeps going. Every request checks the heap first and is
// skipped, not attempted, when it wouldn't fit.
#if defined(CONFIG_IDF_TARGET_ESP32)
const bool LOWMEM_BOARD = true;
#else
const bool LOWMEM_BOARD = false;
#endif
const uint32_t TLS_MIN_FREE = 52000, TLS_MIN_BLOCK = 20000;
// Boards without PSRAM can't fit HTTPS beside the waterfall and the IQ stream (a TLS session
// failed there with 70 KB free), so they fetch POTA and PSK Reporter over plain HTTP and do
// updates in a restart of their own (runMaintenance()).
bool lowMem() { return LOWMEM_BOARD && !halSpritePsram(); }

// Read the status line and skip the headers; returns the HTTP status, or -1.
int httpHeaders(Client& c, uint32_t t0, uint32_t limitMs) {
  char line[48];
  int ll = 0, nl = 0, status = -1;
  bool first = true;
  while (millis() - t0 < limitMs && nl < 2) {
    if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    char ch = c.read();
    if (first) {
      if (ch == '\n') {
        line[ll] = 0;
        first = false;
        const char* sp = strchr(line, ' ');
        if (sp) status = atoi(sp + 1);
      } else if (ch != '\r' && ll < (int)sizeof line - 1) line[ll++] = ch;
    }
    if (ch == '\n') nl++;
    else if (ch != '\r') nl = 0;
  }
  return nl >= 2 ? status : -1;
}
volatile bool spriteLoanReq = false, spriteLoaned = false;

TaskHandle_t tciTaskH = nullptr, conTaskH = nullptr, spotTaskH = nullptr;

void memReport(const char* what) {
  // MALLOC_CAP_8BIT: memory that data and network buffers can use (ESP.getFreeHeap() on the
  // classic ESP32 also counts instruction RAM, which they can't)
  Serial.printf("[mem] %s: free %u, largest block %u, lowest ever %u\n", what,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
  if (!strcmp(what, "running") && tciTaskH)    // stack each task has never used (bytes): near 0 = too small
    Serial.printf("[mem] stack headroom: tci %u, console %u, spots %u, loop %u\n",
                  (unsigned)uxTaskGetStackHighWaterMark(tciTaskH), (unsigned)uxTaskGetStackHighWaterMark(conTaskH),
                  (unsigned)uxTaskGetStackHighWaterMark(spotTaskH), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}

// Only one HTTPS session at a time: two would never fit on the boards without PSRAM.
portMUX_TYPE tlsMux = portMUX_INITIALIZER_UNLOCKED;
bool tlsBusy = false;

bool tlsTryLock(uint32_t waitMs) {
  uint32_t t0 = millis();
  for (;;) {
    bool got = false;
    portENTER_CRITICAL(&tlsMux);
    if (!tlsBusy) { tlsBusy = true; got = true; }
    portEXIT_CRITICAL(&tlsMux);
    if (got) return true;
    if (millis() - t0 >= waitMs) return false;
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void tlsUnlock() {
  portENTER_CRITICAL(&tlsMux);
  tlsBusy = false;
  portEXIT_CRITICAL(&tlsMux);
}

// core 0: get room for a TLS session; false = busy or not enough memory, don't try
bool tlsBegin(const char* who) {
  if (!tlsTryLock(0)) return false;
  if (LOWMEM_BOARD && !halSpritePsram()) {
    spriteLoanReq = true;
    for (int i = 0; i < 100 && !spriteLoaned; i++) vTaskDelay(pdMS_TO_TICKS(20));
  }
  memReport(who);
  if (ESP.getFreeHeap() >= TLS_MIN_FREE && ESP.getMaxAllocHeap() >= TLS_MIN_BLOCK) return true;
  Serial.printf("[mem] %s skipped: not enough memory for HTTPS\n", who);
  tlsEnd();
  return false;
}

void tlsEnd() {
  spriteLoanReq = false;
  tlsUnlock();
}



// ---- POTA: the public activator list, read as a stream (about 20 KB of JSON) ----
uint32_t potaDial = 0;

bool potaPoll() {
  if (lowMem()) return potaFetch();
  if (!tlsBegin("POTA")) { setSpotStatus("POTA: not enough free memory right now"); return false; }
  bool ok = potaFetch();
  tlsEnd();
  return ok;
}

bool potaFetch() {
  WiFiClient plain;
  WiFiClientSecure sec;
  sec.setInsecure();                         // public, read-only data
  bool tls = !lowMem();
  Client& c = tls ? (Client&)sec : (Client&)plain;
  c.setTimeout(8);
  if (!c.connect("api.pota.app", tls ? 443 : 80)) { setSpotStatus("POTA: can't reach api.pota.app"); return false; }
  // HTTP/1.0 so the body is not chunked
  c.print("GET /spot/activator HTTP/1.0\r\nHost: api.pota.app\r\nUser-Agent: jeSDR-Companion-Display\r\n"
          "Accept: application/json\r\nConnection: close\r\n\r\n");
  uint32_t t0 = millis();
  int st = httpHeaders(c, t0, 8000);
  if (st != 200) {
    c.stop();
    char t[64];
    if (!tls && st >= 300 && st < 400) snprintf(t, sizeof t, "POTA: api.pota.app needs HTTPS, which this board can't fit");
    else snprintf(t, sizeof t, "POTA: api.pota.app answered %d", st);
    setSpotStatus(t);
    return false;
  }
  char buf[48], key[16] = "", call[12] = "", freq[16] = "", pmode[8] = "", ref[12] = "";
  int bl = 0, count = 0;
  bool inStr = false, esc = false, haveStr = false;
  while (millis() - t0 < 15000) {
    if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    char ch = c.read();
    if (inStr) {
      if (esc) esc = false;
      else if (ch == '\\') esc = true;
      else if (ch == '"') { inStr = false; buf[bl] = 0; haveStr = true; }
      else if (bl < (int)sizeof buf - 1) buf[bl++] = ch;
      continue;
    }
    if (ch == '"') { inStr = true; bl = 0; continue; }
    if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') continue;
    if (ch == ':' && haveStr) { strncpy(key, buf, sizeof key - 1); key[sizeof key - 1] = 0; haveStr = false; continue; }
    if (haveStr) {                           // a string value for the current key
      if (!strcmp(key, "activator")) { strncpy(call, buf, sizeof call - 1); call[sizeof call - 1] = 0; }
      else if (!strcmp(key, "frequency")) { strncpy(freq, buf, sizeof freq - 1); freq[sizeof freq - 1] = 0; }
      else if (!strcmp(key, "mode")) { strncpy(pmode, buf, sizeof pmode - 1); pmode[sizeof pmode - 1] = 0; }
      else if (!strcmp(key, "reference")) { strncpy(ref, buf, sizeof ref - 1); ref[sizeof ref - 1] = 0; }
      haveStr = false;
    }
    if (ch == '{') { call[0] = freq[0] = pmode[0] = ref[0] = 0; key[0] = 0; }
    else if (ch == '}') {
      double khz = atof(freq);
      if (call[0] && khz > 100) { spotAdd((uint32_t)(khz * 1000 + 0.5), call, SP_POTA, 180000, pmode, ref, 0); count++; }
      call[0] = freq[0] = pmode[0] = ref[0] = 0;
    }
  }
  c.stop();
  char t[48];
  snprintf(t, sizeof t, "POTA: %d activators on the air", count);
  setSpotStatus(t);
  return true;
}

// ---- DX cluster / RBN: "DX de SPOTTER:  14025.0  JA1ABC   comment   1234Z" ----
void clusterLine(const char* line, bool rbnFeed) {
  if (strncmp(line, "DX de ", 6)) return;
  const char* colon = strchr(line + 6, ':');
  if (!colon) return;
  bool rbn = rbnFeed;
  for (const char* q = line + 6; q < colon; q++) if (q[0] == '-' && q[1] == '#') rbn = true;   // skimmer
  char* end;
  double khz = strtod(colon + 1, &end);
  if (khz < 100 || end == colon + 1) return;
  while (*end == ' ') end++;
  char call[12];
  int k = 0;
  while (*end && *end != ' ' && k < 11) call[k++] = *end++;
  call[k] = 0;
  if (k < 3) return;
  if (myCall[0] && !strcasecmp(call, myCall)) {      // someone spotted us
    const char* db = strstr(end, " dB");
    int snr = -99;
    if (db) { const char* q = db; while (q > end && q[-1] == ' ') q--; while (q > end && (isdigit(q[-1]) || q[-1] == '-')) q--; snr = atoi(q); }
    char spotter[16];
    int sl = 0;
    for (const char* q = line + 6; q < colon && sl < 15; q++) if (*q != ' ') spotter[sl++] = *q;
    spotter[sl] = 0;
    rbnHeardMe(spotter, khz, snr);
    return;
  }
  // RBN: "CW    24 dB  28 WPM  CQ"; cluster: free comment
  while (*end == ' ') end++;
  const char* cmt = end;                             // the whole comment, for "UP 2" and "QSX ..."
  char mode[6] = "", info[12] = "";
  if (rbn) {
    int m = 0;
    while (end[m] && end[m] != ' ' && m < 5) { mode[m] = end[m]; m++; }
    mode[m] = 0;
    const char* db = strstr(end, " dB");
    if (db) {
      const char* q = db;
      while (q > end && (isdigit(q[-1]) || q[-1] == '-')) q--;
      snprintf(info, sizeof info, "%d dB", atoi(q));
    }
  } else {
    int m = 0;
    while (end[m] && m < 11 && !(end[m] == ' ' && end[m + 1] == ' ')) { info[m] = end[m]; m++; }
    info[m] = 0;
    if (!strncasecmp(info, "FT8", 3) || !strncasecmp(info, "FT4", 3) || !strncasecmp(info, "CW", 2)) {
      int k2 = 0;
      while (info[k2] && info[k2] != ' ' && k2 < 5) { mode[k2] = toupper(info[k2]); k2++; }
      mode[k2] = 0;
    }
  }
  uint32_t hz = (uint32_t)(khz * 1000 + 0.5);
  spotAdd(hz, call, rbn ? SP_RBN : SP_CLUSTER, rbn ? 600000 : 900000, mode, info, rbn ? 0 : splitFromComment(cmt, hz));
}

bool containsNoCase(const char* s, const char* w) {
  for (; *s; s++) {
    int i = 0;
    while (w[i] && tolower((unsigned char)s[i]) == w[i]) i++;
    if (!w[i]) return true;
  }
  return false;
}

void spotTask(void*) {
  WiFiClient cl;
  uint32_t lastPota = 0, nextTry = 0, connAt = 0;
  bool loggedIn = false, online = false;
  char line[200];
  int ln = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(20));
    if (otaState == OTA_RUNNING) { if (online) { cl.stop(); online = false; } continue; }   // updating
    if (WiFi.status() != WL_CONNECTED) { if (online) { cl.stop(); online = false; } continue; }
    otaPollCheck();
    if (spotRestart) {
      spotRestart = false;
      if (online) { cl.stop(); online = false; }
      if (!S.pota) spotsClear(SP_POTA);
      if (!S.cluster) { spotsClear(SP_CLUSTER); spotsClear(SP_RBN); }
      lastPota = 0;
      nextTry = millis();
      setSpotStatus(S.pota || S.cluster ? "spots: starting" : "spots off");
    }
    // POTA once a minute, and soon after a band change
    if (S.pota && rig.freq) {
      bool moved = potaDial && labs((long)rig.freq - (long)potaDial) > 300000;
      uint32_t every = LOWMEM_BOARD ? 120000 : 60000;
      if (!lastPota || millis() - lastPota > every || (moved && millis() - lastPota > 10000)) {
        lastPota = millis();
        potaDial = rig.freq;
        potaPoll();
      }
    }
    // PSK Reporter: when asked, and every 5 minutes while the map is open
    bool autoHeard = screen == SCR_HEARD && heardAt && millis() - heardAt > PSKR_MIN_GAP;
    if (heardWant || autoHeard) {
      if (!heardAt || millis() - heardAt >= PSKR_MIN_GAP) {
        heardWant = false;
        heardAt = millis();
        if (!pskrPoll()) heardAt = millis() - PSKR_MIN_GAP + 30000;   // failed: allow a retry in 30 s
      } else if (heardWant) {
        heardWant = false;
        char t[64];
        snprintf(t, sizeof t, "PSK Reporter allows one query per 5 min: %d s to go",
                 (int)((PSKR_MIN_GAP - (millis() - heardAt)) / 1000));
        setHeardStatus(t);
      }
    }
    // solar and band conditions: every 30 minutes, or when asked
    if (S.solar && (solarWant || !solarAt || millis() - solarAt > 1800000UL) &&
        (int32_t)(millis() - solarRetry) >= 0) {
      solarWant = false;
      if (solarFetch()) solarAt = millis();
      else solarRetry = millis() + 300000;        // failed: try again in 5 minutes
      solarDirty = true;
    }
    String hp = clusterHostPort();
    if (!S.cluster || !hp.length()) { if (online) { cl.stop(); online = false; } continue; }
    if (!myCall[0]) { setSpotStatus("cluster: waiting for your callsign from jeSDR"); continue; }
    if (!online || !cl.connected()) {
      if (online) { cl.stop(); online = false; setSpotStatus("cluster: disconnected, retrying"); nextTry = millis() + 20000; }
      if ((int32_t)(millis() - nextTry) < 0) continue;
      int c = hp.lastIndexOf(':');
      String host = c > 0 ? hp.substring(0, c) : hp;
      int port = c > 0 ? hp.substring(c + 1).toInt() : 23;
      char t[64];
      if (!cl.connect(host.c_str(), port, 5000)) {
        snprintf(t, sizeof t, "cluster: can't reach %s", host.c_str());
        setSpotStatus(t);
        nextTry = millis() + 60000;
        continue;
      }
      online = true;
      loggedIn = false;
      connAt = millis();
      ln = 0;
      snprintf(t, sizeof t, "cluster: logging in to %s", host.c_str());
      setSpotStatus(t);
    }
    bool rbnFeed = S.cluster == 2 || S.cluster == 3;
    while (cl.available()) {
      char ch = cl.read();
      if (ch == '\r') continue;
      if (ch == '\n') { line[ln] = 0; clusterLine(line, rbnFeed); ln = 0; continue; }
      if (ln < (int)sizeof line - 1) line[ln++] = ch;
      if (!loggedIn && (ch == ':' || ch == '>')) {     // "login:", "Please enter your call:"
        line[ln] = 0;
        if (containsNoCase(line, "call") || containsNoCase(line, "login")) {
          cl.printf("%s\r\n", myCall);
          loggedIn = true;
          char t[64];
          snprintf(t, sizeof t, "cluster: %s, logged in as %s", CLUSTER_NAME[S.cluster], myCall);
          setSpotStatus(t);
        }
      }
    }
    if (!loggedIn && millis() - connAt > 6000) {      // no prompt seen: send the call anyway
      cl.printf("%s\r\n", myCall);
      loggedIn = true;
    }
  }
}

// ---- who heard me: PSK Reporter reception reports and RBN skimmers hearing our call ----
const int HEARD_MAX = 100, RBN_HEARD_MAX = 16;
HeardRx heard[HEARD_MAX];
volatile int heardN = 0;
HeardRx rbnHeard[RBN_HEARD_MAX];
int rbnHeardN = 0;
portMUX_TYPE heardMux = portMUX_INITIALIZER_UNLOCKED;
char heardStatus[64] = "tap Update to ask PSK Reporter";
volatile bool heardWant = false, heardDirty = false;
uint32_t heardAt = 0;                         // last PSK Reporter query, millis()

void setHeardStatus(const char* t) {
  strncpy(heardStatus, t, sizeof heardStatus - 1);
  heardStatus[sizeof heardStatus - 1] = 0;
  heardDirty = true;
}

// an RBN skimmer reported our own call (from the RBN feed of the spot cluster)
void rbnHeardMe(const char* skimmer, double khz, int snr) {
  char call[12];
  int k = 0;
  for (const char* p = skimmer; *p && *p != '-' && *p != ':' && k < 11; p++) call[k++] = *p;
  call[k] = 0;
  portENTER_CRITICAL(&heardMux);
  int slot = -1;
  for (int i = 0; i < rbnHeardN; i++) if (!strcmp(rbnHeard[i].call, call)) slot = i;
  if (slot < 0) {
    if (rbnHeardN < RBN_HEARD_MAX) slot = rbnHeardN++;
    else { slot = 0; for (int i = 1; i < rbnHeardN; i++) if (rbnHeard[i].ms < rbnHeard[slot].ms) slot = i; }
  }
  HeardRx& h = rbnHeard[slot];
  strcpy(h.call, call);
  h.lat = h.lon = NAN;
  h.snr = snr;
  h.hz = (uint32_t)(khz * 1000 + 0.5);
  h.ms = millis();
  strcpy(h.mode, "CW");
  portEXIT_CRITICAL(&heardMux);
  heardDirty = true;
}

// PSK Reporter: who received our call sign in the last 30 minutes (streamed XML)
bool pskrPoll() {
  if (!myCall[0]) { setHeardStatus("waiting for your call sign from jeSDR"); return false; }
  if (lowMem()) return pskrFetch();
  if (!tlsBegin("PSK Reporter")) { setHeardStatus("not enough free memory right now, retrying"); return false; }
  bool ok = pskrFetch();
  tlsEnd();
  return ok;
}

bool pskrFetch() {
  setHeardStatus("asking PSK Reporter...");
  WiFiClient plain;
  WiFiClientSecure sec;
  sec.setInsecure();
  bool tls = !lowMem();
  Client& c = tls ? (Client&)sec : (Client&)plain;
  c.setTimeout(10);
  if (!c.connect("retrieve.pskreporter.info", tls ? 443 : 80)) { setHeardStatus("can't reach PSK Reporter"); return false; }
  char req[256];
  snprintf(req, sizeof req,
           "GET /query?senderCallsign=%s&flowStartSeconds=-1800&rronly=1&noactive=1&appcontact=jeSDR-Companion-Display HTTP/1.0\r\n"
           "Host: retrieve.pskreporter.info\r\nUser-Agent: jeSDR-Companion-Display\r\nConnection: close\r\n\r\n", myCall);
  c.print(req);
  int st = httpHeaders(c, millis(), 10000);
  if (st != 200) {
    c.stop();
    char t[64];
    if (!tls && st >= 300 && st < 400) snprintf(t, sizeof t, "PSK Reporter needs HTTPS, which this board can't fit");
    else snprintf(t, sizeof t, "PSK Reporter answered %d", st);
    setHeardStatus(t);
    return false;
  }
  HeardRx* tmp = (HeardRx*)malloc(HEARD_MAX * sizeof(HeardRx));   // only while fetching
  if (!tmp) { c.stop(); setHeardStatus("not enough free memory right now"); return false; }
  int n = 0;
  uint32_t t0 = millis();
  // tiny attribute scanner: <receptionReport name="value" ... />
  char tag[20], name[24], val[24];
  int tl = 0, nl = 0, vl = 0, state = 0;    // 0 text, 1 tag name, 2 attr name, 3 attr value
  bool inReport = false, quoted = false;
  HeardRx cur;
  char loc[8] = "";
  int body = 2;                              // headers already read
  while (millis() - t0 < 20000) {
    if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    char ch = c.read();
    if (body < 2) { if (ch == '\n') body++; else if (ch != '\r') body = 0; continue; }   // skip headers
    switch (state) {
      case 0:
        if (ch == '<') { state = 1; tl = 0; }
        break;
      case 1:
        if (ch == ' ' || ch == '/' || ch == '>') {
          tag[tl] = 0;
          inReport = !strcmp(tag, "receptionReport");
          if (inReport) { memset(&cur, 0, sizeof cur); cur.lat = cur.lon = NAN; cur.snr = -99; loc[0] = 0; }
          state = ch == ' ' ? 2 : 0;
          nl = 0;
        } else if (tl < (int)sizeof tag - 1) tag[tl++] = ch;
        break;
      case 2:
        if (ch == '=') { name[nl] = 0; state = 3; vl = 0; quoted = false; }
        else if (ch == '>') {                     // end of the tag
          if (inReport && cur.call[0] && n < HEARD_MAX) {
            double la, lo;
            if (gridToLatLon(loc, la, lo)) { cur.lat = la; cur.lon = lo; }
            bool dup = false;
            for (int i = 0; i < n && !dup; i++)
              if (!strcmp(tmp[i].call, cur.call)) { dup = true; if (cur.snr > tmp[i].snr) tmp[i].snr = cur.snr; }
            if (!dup) { cur.ms = millis(); tmp[n++] = cur; }
          }
          inReport = false;
          state = 0;
        } else if (ch != ' ' && ch != '/' && nl < (int)sizeof name - 1) name[nl++] = ch;
        break;
      case 3:
        if (!quoted) { if (ch == '"') quoted = true; break; }
        if (ch == '"') {
          val[vl] = 0;
          if (inReport) {
            if (!strcmp(name, "receiverCallsign")) { strncpy(cur.call, val, 11); cur.call[11] = 0; }
            else if (!strcmp(name, "receiverLocator")) { strncpy(loc, val, 7); loc[7] = 0; }
            else if (!strcmp(name, "sNR")) cur.snr = atoi(val);
            else if (!strcmp(name, "frequency")) cur.hz = strtoul(val, nullptr, 10);
            else if (!strcmp(name, "mode")) { strncpy(cur.mode, val, 5); cur.mode[5] = 0; }
          }
          state = 2;
          nl = 0;
        } else if (vl < (int)sizeof val - 1) val[vl++] = ch;
        break;
    }
  }
  c.stop();
  portENTER_CRITICAL(&heardMux);
  memcpy(heard, tmp, n * sizeof(HeardRx));
  heardN = n;
  portEXIT_CRITICAL(&heardMux);
  free(tmp);
  char t[64];
  if (n) snprintf(t, sizeof t, "PSK Reporter: %d station%s, last 30 min", n, n == 1 ? "" : "s");
  else snprintf(t, sizeof t, "PSK Reporter: nobody in the last 30 min");
  setHeardStatus(t);
  return true;
}

// labels drawn on the spectrum this frame, for tap-to-tune
struct SpotHit { int16_t x0, x1, y0, y1; uint32_t hz, txHz; };
SpotHit spotHits[24];
int spotHitN = 0;


// a tap on or near a spot label tunes to the spot exactly
// ---- Split from a cluster spot ----------------------------------------------------------
// "UP 2", "UP2", "up 5-10" (the first number), "DN 1" / "DOWN 1": kHz from the DX's frequency.
// "QSX 14025.5", "LSN 14.195", "LISTENING 7165": where the DX listens, in kHz or MHz.
// Anything that lands more than 200 kHz away is ignored.
uint32_t splitFromComment(const char* c, uint32_t hz) {
  for (const char* p = c; *p; p++) {
    if (p != c && isalnum((unsigned char)p[-1])) continue;          // word starts only
    int sign = 0, absolute = 0, wl = 0;
    if (!strncasecmp(p, "UP", 2)) { sign = 1; wl = 2; }
    else if (!strncasecmp(p, "DOWN", 4)) { sign = -1; wl = 4; }
    else if (!strncasecmp(p, "DN", 2)) { sign = -1; wl = 2; }
    else if (!strncasecmp(p, "QSX", 3)) { absolute = 1; wl = 3; }
    else if (!strncasecmp(p, "LSN", 3)) { absolute = 1; wl = 3; }
    else if (!strncasecmp(p, "LISTENING", 9)) { absolute = 1; wl = 9; }
    else continue;
    const char* q = p + wl;
    if (isalpha((unsigned char)*q)) continue;                        // "UPDATE", "DNX"...
    while (*q == ' ' || *q == ':') q++;
    if (!isdigit((unsigned char)*q)) continue;
    double v = atof(q);
    int64_t tx;
    if (sign) {
      if (v <= 0 || v > 100) continue;
      tx = (int64_t)hz + sign * (int64_t)(v * 1000 + 0.5);
    } else if (absolute) {
      if (v >= 1000) tx = (int64_t)(v * 1000 + 0.5);                // kHz
      else if (v >= 1.8 && v < 60) tx = (int64_t)(v * 1e6 + 0.5);    // MHz
      else continue;
    } else continue;
    if (tx <= 0 || llabs(tx - (int64_t)hz) > 200000 || tx == hz) continue;
    return (uint32_t)tx;
  }
  return 0;
}

uint32_t splitTxHz = 0;          // transmit frequency we set from a spot (0 = none)
bool splitFromSpot = false;

// Tune to a spot; when the DX listens elsewhere, turn split on with the transmitter there.
// A spot without a split turns off a split that an earlier spot turned on.
void tuneToSpot(uint32_t hz, uint32_t txHz) {
  if (locked) return;
  setFreq(hz);
  if (txHz) {
    char cmd[32];
    rigSet("S 1 VFOB");
    snprintf(cmd, sizeof cmd, "I %lu", (unsigned long)txHz);
    if (!rigSet(cmd) && tciUp) {                  // no set_split_freq: set VFO B over TCI instead
      snprintf(cmd, sizeof cmd, "vfo:0,1,%lu;", (unsigned long)txHz);
      tciQueue(cmd);
      tciQueue("split_enable:0,true;");
    }
    CTL[C_SPLIT].on = CTL[C_SPLIT].known = true;
    splitTxHz = txHz;
    splitFromSpot = true;
    applyHpFreqs();                               // (HPSDR: the TX NCO)
    dSub = dCtl = true;
  } else if (splitFromSpot && CTL[C_SPLIT].on) {
    rigSet("S 0 VFOA");
    if (tciUp) tciQueue("split_enable:0,false;");
    CTL[C_SPLIT].on = false;
    splitTxHz = 0;
    splitFromSpot = false;
    applyHpFreqs();
    dSub = dCtl = true;
  }
}

bool spotTap(int x, int y) {
  for (int i = 0; i < spotHitN; i++) {
    const SpotHit& h = spotHits[i];
    if (x >= h.x0 - 4 && x <= h.x1 + 4 && y >= h.y0 - 4 && y <= h.y1 + 3) { tuneToSpot(h.hz, h.txHz); return true; }
  }
  return false;
}

void demoSpots() {
  const struct { uint32_t hz; const char* call; uint8_t src; const char* mode; const char* info; } D[] = {
    {14061000, "DG8WA", SP_POTA, "CW", "DE-0603"}, {14065500, "JA1QRZ", SP_RBN, "CW", "21 dB"},
    {14067200, "VK2DEF", SP_CLUSTER, "", "CQ DX"}, {14075800, "K4SWL", SP_POTA, "FT8", "US-2843"},
    {14070400, "EA8ZZ", SP_RBN, "CW", "12 dB"}, {14078300, "W9XYZ", SP_CLUSTER, "FT8", "FT8 -12dB"},
    {14244000, "N0POT", SP_POTA, "SSB", "US-1234"}, {14025500, "VP8XYZ", SP_CLUSTER, "CW", "UP 1"}};
  for (auto& d : D) spotAdd(d.hz, d.call, d.src, 3600000, d.mode, d.info, d.src == SP_CLUSTER ? splitFromComment(d.info, d.hz) : 0);
}

void demoHeard() {
  const struct { const char* call; const char* grid; int snr; } D[] = {
    {"DL1ABC", "JO62QM", -14}, {"G4HIJ", "IO91WM", -9}, {"VK2DEF", "QF56OD", -21}, {"JA1QRZ", "PM95VQ", -17},
    {"K1ABC", "FN42AX", 4}, {"W6XYZ", "CM87UX", -3}, {"PY2AA", "GG66RM", -12}, {"ZS6CCY", "KG44DE", -19},
    {"KH6LC", "BL11AQ", -15}, {"EA8ZZ", "IL18AA", -6}, {"VE3NEA", "FN03GV", 2}, {"LU1XX", "GF05TJ", -11}};
  heardN = 0;
  for (auto& d : D) {
    HeardRx& h = heard[heardN++];
    strcpy(h.call, d.call);
    double la, lo;
    gridToLatLon(d.grid, la, lo);
    h.lat = la; h.lon = lo; h.snr = d.snr; h.hz = 14075000; h.ms = millis();
    strcpy(h.mode, "FT8");
  }
  rbnHeardMe("W3LPL-#", 14025.0, 24);
  rbnHeardMe("K9LC-#", 14025.0, 18);
  rbnHeardMe("DK8NE-#", 14025.0, 7);
  heardAt = millis();
  setHeardStatus("demo data");
}

// ---- maps: the sun, distances, and a copy of who heard us (shared by every screen) ----
HeardRx heardSnap[HEARD_MAX];                 // one copy for drawing (the fetch runs on the other core)

// ============================================================================
// Sun position and the world map with day and night (the grayline)
// ============================================================================
// Subsolar point now, from the Astronomical Almanac's low-precision formulas (good to
// better than a degree, plenty for a map).
bool sunPos(double& lat, double& lon) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;            // no clock yet
  const double R = M_PI / 180.0;
  double d = (now - 946728000.0) / 86400.0;      // days since 2000-01-01 12:00 UTC
  double g = fmod(357.529 + 0.98560028 * d, 360.0) * R;
  double q = fmod(280.459 + 0.98564736 * d, 360.0);
  double lam = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * R;
  double e = (23.439 - 0.00000036 * d) * R;
  double ra = atan2(cos(e) * sin(lam), cos(lam)) / R;
  double gmst = fmod(280.46061837 + 360.98564736629 * d, 360.0);
  lat = asin(sin(e) * sin(lam)) / R;
  lon = fmod(ra - gmst + 540.0, 360.0) - 180.0;
  if (lon < -180) lon += 360;
  return true;
}

// sine of the sun's elevation at a place (> 0 day, below -0.105 = more than 6 degrees down)
double sunSinElev(double lat, double lon, double slat, double slon) {
  const double R = M_PI / 180.0;
  return sin(lat * R) * sin(slat * R) + cos(lat * R) * cos(slat * R) * cos((lon - slon) * R);
}

double gcKm(double la1, double lo1, double la2, double lo2) {
  const double d2r = M_PI / 180.0;
  double p1 = la1 * d2r, p2 = la2 * d2r, dl = (lo2 - lo1) * d2r;
  double a = sin((p2 - p1) / 2) * sin((p2 - p1) / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
  return 2 * 6371.0 * atan2(sqrt(a), sqrt(1 - a));
}

int heardCopy() {
  portENTER_CRITICAL(&heardMux);
  int n = heardN;
  memcpy(heardSnap, heard, n * sizeof(HeardRx));
  portEXIT_CRITICAL(&heardMux);
  return n;
}
