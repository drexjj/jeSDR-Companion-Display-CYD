// M5Stack Tab5 screen: SETUP on the display itself (Wi-Fi network and password, jeSDR's address,
// waterfall, brightness), a Wi-Fi network list and an on-screen keyboard. Everything else is on
// the web page. (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
void drawSetup(); void drawSetupRow(int r);
const int TITLE_H = 90;

void drawTitle(const char* title, const char* right) {
  tft.fillRect(0, 0, W, TITLE_H, PANEL);
  tft.drawFastHLine(0, TITLE_H - 1, W, EDGE);
  Btn back = {16, 14, 200, TITLE_H - 28, ""};
  tft.drawRoundRect(back.x, back.y, back.w, back.h, 12, ACCENT);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(ACCENT, PANEL);
  tft.drawString("Back", back.x + back.w / 2, TITLE_H / 2);
  if (right) {
    tft.drawRoundRect(W - 216, 14, 200, TITLE_H - 28, 12, ACCENT);
    tft.drawString(right, W - 116, TITLE_H / 2);
  }
  tft.setTextColor(TEXT, PANEL);
  tft.drawString(title, W / 2, TITLE_H / 2);
}
bool hitBack(int x, int y) { return y < TITLE_H && x < 230; }
bool hitRight(int x, int y) { return y < TITLE_H && x > W - 230; }

// The speaker volume in a title bar (FT8 decodes, macros): -  SPKR 25%  +. With it the title
// moves left to make room.
const int SPK_M = 760, SPK_V = 840, SPK_P = 960, SPK_BW = 76;   // minus, value, plus
bool spkShown() { return volIsSpeaker(); }
void drawSpkTitle() {
  if (!spkShown()) return;
  tft.fillRect(SPK_M - 6, 4, SPK_P + SPK_BW - SPK_M + 12, TITLE_H - 8, PANEL);
  for (int k = 0; k < 2; k++) {
    int x = k ? SPK_P : SPK_M;
    tft.drawRoundRect(x, 14, SPK_BW, TITLE_H - 28, 12, ACCENT);
    tft.fillRect(x + 22, TITLE_H / 2 - 3, SPK_BW - 44, 6, ACCENT);
    if (k) tft.fillRect(x + SPK_BW / 2 - 3, TITLE_H / 2 - 16, 6, 32, ACCENT);
  }
  tft.setTextDatum(top_center);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextColor(DIM, PANEL);
  tft.drawString("SPKR", (SPK_V + SPK_P) / 2, 10);
  tft.setTextDatum(bottom_center);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextColor(TEXT, PANEL);
  tft.drawString((String(spkVol()) + "%").c_str(), (SPK_V + SPK_P) / 2, TITLE_H - 8);
}
void drawTitleSpk(const char* title, const char* right) {
  if (!spkShown()) { drawTitle(title, right); return; }
  drawTitle("", right);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(TEXT, PANEL);
  tft.drawString(title, (230 + SPK_M) / 2, TITLE_H / 2);
  drawSpkTitle();
}
bool hitSpk(int x, int y) {                     // true if the tap was on - or +
  if (!spkShown() || y >= TITLE_H) return false;
  int d = x >= SPK_M - 10 && x < SPK_M + SPK_BW + 10 ? -5 : (x >= SPK_P - 10 && x < SPK_P + SPK_BW + 10 ? 5 : 0);
  if (!d) return x >= SPK_M && x < SPK_P + SPK_BW;   // between them: ignore
  spkVol() = constrain(spkVol() + d, 0, 100);
  spkApply();
  CTL[C_VOL].value = spkVol() / 100.0f;
  volSaveAt = millis();
  drawSpkTitle();
  return true;
}

// ---------------- keyboard ----------------
enum KbFor { KB_PASS, KB_SSID, KB_HOST, KB_DXCALL, KB_RST, KB_FTM, KB_LOGF, KB_LOGQ, KB_KNPIN, KB_MYCALL, KB_MYGRID, KB_DGTX };
void dgKbDone(bool ok, const String& t);       // ui_tab5/digi.h: the digital modes' message line
void drawKnobT5(); void knobPinDone(const String& t);   // the Tuning knob page, below
void logKbDone(KbFor f, const String& t);       // ui_tab5/logbook.h
KbFor kbFor = KB_PASS;
String kbText, kbPrompt, kbSsid;
bool kbFresh = false;                    // opened from the USB keyboard: the first key typed replaces the text
int kbLayer = 0;                         // 0 lower, 1 upper, 2 symbols
const int KB_Y = 250, KEY_H = 88, KEY_GAP = 8;
const char* KB_ROWS[3][4] = {
  {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"},
  {"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
  {"!@#$%^&*()", "-_=+[]{};:", "'\"/\\|<>,?", "~`.$"},
};
struct Key { int x, y, w, h; int code; };   // code: char, or -1 shift, -2 back, -3 layer, -4 space, -5 OK
Key keys[60];
int nKeys = 0;

void layoutKeys() {
  nKeys = 0;
  const int kw = (W - 32 - 9 * KEY_GAP) / 10;
  for (int r = 0; r < 4; r++) {
    const char* s = KB_ROWS[kbLayer][r];
    int n = strlen(s), extra = (r == 3) ? 2 : 0;
    int rowW = (n + extra * 1.5) * (kw + KEY_GAP);
    int x = (W - rowW) / 2, y = KB_Y + r * (KEY_H + KEY_GAP);
    if (r == 3) { keys[nKeys++] = {x, y, (int)(kw * 1.5), KEY_H, -1}; x += (int)(kw * 1.5) + KEY_GAP; }
    for (int i = 0; i < n; i++) { keys[nKeys++] = {x, y, kw, KEY_H, (unsigned char)s[i]}; x += kw + KEY_GAP; }
    if (r == 3) keys[nKeys++] = {x, y, (int)(kw * 1.5), KEY_H, -2};
  }
  int y = KB_Y + 4 * (KEY_H + KEY_GAP);          // #+=  space  .  -  OK
  const int dotW = 120;
  keys[nKeys++] = {16, y, 200, KEY_H, -3};
  int spX = 16 + 200 + KEY_GAP, okX = W - 16 - 200, dotX = okX - KEY_GAP - 2 * dotW - KEY_GAP;
  keys[nKeys++] = {spX, y, dotX - KEY_GAP - spX, KEY_H, -4};
  keys[nKeys++] = {dotX, y, dotW, KEY_H, '.'};
  keys[nKeys++] = {dotX + dotW + KEY_GAP, y, dotW, KEY_H, '-'};
  keys[nKeys++] = {okX, y, 200, KEY_H, -5};
}

void drawKbText() {
  tft.fillRoundRect(16, TITLE_H + 50, W - 32, 90, 12, PANEL);
  tft.drawRoundRect(16, TITLE_H + 50, W - 32, 90, 12, ACCENT);
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextDatum(middle_left);
  tft.setTextColor(TEXT, PANEL);
  String t = kbText + "_";
  while (t.length() > 1 && tft.textWidth(t.c_str()) > W - 80) t.remove(0, 1);
  tft.drawString(t.c_str(), 40, TITLE_H + 95);
}

void drawKeys() {
  layoutKeys();
  tft.fillRect(0, KB_Y - 4, W, H - KB_Y + 4, BG);
  for (int i = 0; i < nKeys; i++) {
    const Key& k = keys[i];
    bool special = k.code < 0;
    tft.fillRoundRect(k.x, k.y, k.w, k.h, 10, special ? EDGE : PANEL);
    tft.drawRoundRect(k.x, k.y, k.w, k.h, 10, k.code == -5 ? GREEN : EDGE);
    char lbl[12];
    switch (k.code) {
      case -1: strcpy(lbl, kbLayer == 1 ? "SHIFT" : "Shift"); break;
      case -2: strcpy(lbl, "Del"); break;
      case -3: strcpy(lbl, kbLayer == 2 ? "abc" : "#+="); break;
      case -4: strcpy(lbl, "space"); break;
      case -5: strcpy(lbl, "OK"); break;
      default: lbl[0] = (char)k.code; lbl[1] = 0;
    }
    tft.setFont(special ? &fonts::FreeSans18pt7b : &fonts::FreeSansBold18pt7b);
    tft.setTextDatum(middle_center);
    tft.setTextColor(k.code == -5 ? GREEN : TEXT, special ? EDGE : PANEL);
    tft.drawString(lbl, k.x + k.w / 2, k.y + k.h / 2);
  }
}

void showKeys(KbFor f, const String& prompt, const String& start) {
  page = PG_KEYS;
  kbFor = f; kbPrompt = prompt; kbText = start; kbLayer = 0; kbFresh = false;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Enter text", nullptr);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextDatum(top_left);
  tft.setTextColor(DIM, BG);
  tft.drawString(prompt.c_str(), 24, TITLE_H + 10);
  drawKbText();
  drawKeys();
  tft.endWrite();
}

void kbDone() {
  switch (kbFor) {
    case KB_SSID:
      kbSsid = kbText;
      showKeys(KB_PASS, "Password for " + kbSsid + " (leave empty for an open network)", "");
      return;
    case KB_PASS:
      if (kbSsid.length()) S.ssid = kbSsid;
      kbSsid = "";
      S.pass = kbText;
      saveSettings();
      Serial.printf("[setup] Wi-Fi set to %s\n", S.ssid.c_str());
      startNetwork();
      break;
    case KB_HOST:
      if (kbText.length() || S.radio == RADIO_HPSDR1) { S.host = kbText; saveSettings(); startNetwork(); }   // HPSDR: empty = find it
      break;
    case KB_MYCALL:
      if (cleanCall(kbText).length() >= 3) setMyCall(kbText);
      break;
    case KB_MYGRID:
      if (gridValid(cleanGrid(kbText))) setMyGrid(kbText);
      break;
    case KB_DXCALL: dxCall = kbText; dxCall.toUpperCase(); drawMacrosT5(); return;
    case KB_RST:    if (kbText.length()) dxRst = kbText; drawMacrosT5(); return;
    case KB_FTM:    S.ftm[ftEditIdx] = kbText; saveSettings(); drawMacrosT5(); return;
    case KB_LOGF: case KB_LOGQ: logKbDone(kbFor, kbText); return;
    case KB_KNPIN:  knobPinDone(kbText); return;
    case KB_DGTX:   dgKbDone(true, kbText); return;
  }
  drawSetup();
}

void onKeysPress(int x, int y) {
  if (hitBack(x, y)) {
    kbSsid = "";
    if (kbFor == KB_DXCALL || kbFor == KB_RST || kbFor == KB_FTM) drawMacrosT5();
    else if (kbFor == KB_LOGF) drawLogFormT5();
    else if (kbFor == KB_LOGQ) drawLogListT5();
    else if (kbFor == KB_KNPIN) drawKnobT5();
    else if (kbFor == KB_DGTX) dgKbDone(false, kbText);
    else drawSetup();
    return;
  }
  for (int i = 0; i < nKeys; i++) {
    const Key& k = keys[i];
    if (x < k.x || x >= k.x + k.w || y < k.y || y >= k.y + k.h) continue;
    switch (k.code) {
      case -1: kbLayer = kbLayer == 1 ? 0 : 1; tft.startWrite(); drawKeys(); tft.endWrite(); return;
      case -3: kbLayer = kbLayer == 2 ? 0 : 2; tft.startWrite(); drawKeys(); tft.endWrite(); return;
      case -2: if (kbText.length()) kbText.remove(kbText.length() - 1); break;
      case -4: kbText += ' '; break;
      case -5: kbDone(); return;
      default:
        kbText += (char)k.code;
        if (kbLayer == 1) { kbLayer = 0; tft.startWrite(); drawKeys(); tft.endWrite(); }   // one capital
    }
    tft.startWrite(); drawKbText(); tft.endWrite();
    return;
  }
}

// ---------------- Wi-Fi list ----------------
const int NET_MAX = 8;
String netName[NET_MAX];
int netRssi[NET_MAX], netCount = 0;
bool netOpen[NET_MAX];
const int NET_ROW_H = 62;

void drawWifiList() {
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Choose Wi-Fi", "Rescan");
  for (int i = 0; i < netCount; i++) {
    int y = TITLE_H + 12 + i * (NET_ROW_H + 6);
    bool cur = netName[i] == S.ssid;
    tft.fillRoundRect(16, y, W - 32, NET_ROW_H, 10, cur ? EDGE : PANEL);
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextDatum(middle_left);
    tft.setTextColor(TEXT, cur ? EDGE : PANEL);
    tft.drawString(netName[i].c_str(), 40, y + NET_ROW_H / 2);
    int bars = netRssi[i] > -55 ? 4 : netRssi[i] > -65 ? 3 : netRssi[i] > -75 ? 2 : 1;
    for (int b = 0; b < 4; b++)
      tft.fillRect(W - 140 + b * 18, y + NET_ROW_H - 14 - b * 9, 12, 8 + b * 9, b < bars ? GREEN : EDGE);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextDatum(middle_right);
    tft.setTextColor(DIM, cur ? EDGE : PANEL);
    tft.drawString(netOpen[i] ? "open" : "secured", W - 160, y + NET_ROW_H / 2);
  }
  int y = TITLE_H + 12 + netCount * (NET_ROW_H + 6);
  tft.drawRoundRect(16, y, W - 32, NET_ROW_H, 10, ACCENT);
  tft.setFont(&fonts::FreeSans18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(ACCENT, BG);
  tft.drawString(netCount ? "Other network (type its name)" : "No networks found: type a name", W / 2, y + NET_ROW_H / 2);
  tft.endWrite();
}

void scanWifi() {
  page = PG_WIFI;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Choose Wi-Fi", nullptr);
  tft.setFont(&fonts::FreeSans24pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(DIM, BG);
  tft.drawString("Scanning for networks...", W / 2, H / 2);
  tft.endWrite();
  int n = WiFi.scanNetworks();
  if (n < 0) { WiFi.disconnect(); delay(100); n = WiFi.scanNetworks(); }
  netCount = 0;
  for (int i = 0; i < n && netCount < NET_MAX; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool dup = false;
    for (int k = 0; k < netCount; k++) if (netName[k] == s) dup = true;
    if (dup) continue;
    netName[netCount] = s; netRssi[netCount] = WiFi.RSSI(i); netOpen[netCount] = WiFi.encryptionType(i) == 0;
    netCount++;
  }
  WiFi.scanDelete();
  for (int a = 0; a < netCount; a++)                       // strongest first
    for (int b = a + 1; b < netCount; b++)
      if (netRssi[b] > netRssi[a]) {
        String t = netName[a]; netName[a] = netName[b]; netName[b] = t;
        int r = netRssi[a]; netRssi[a] = netRssi[b]; netRssi[b] = r;
        bool o = netOpen[a]; netOpen[a] = netOpen[b]; netOpen[b] = o;
      }
  if (WiFi.status() != WL_CONNECTED && wifiConfigured()) WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  drawWifiList();
}

void onWifiPress(int x, int y) {
  if (hitBack(x, y)) { drawSetup(); return; }
  if (hitRight(x, y)) { scanWifi(); return; }
  int i = (y - TITLE_H - 12) / (NET_ROW_H + 6);
  if (y < TITLE_H + 12 || i < 0 || i > netCount) return;
  if (i == netCount) { showKeys(KB_SSID, "Network name (SSID)", ""); return; }
  kbSsid = netName[i];
  if (netOpen[i]) { kbText = ""; kbFor = KB_PASS; kbDone(); return; }
  showKeys(KB_PASS, "Password for " + kbSsid, netName[i] == S.ssid ? S.pass : String(""));
}

// ---------------- SETUP: the CYD's settings, two columns of six, a page of twelve ----------------
enum Row { SR_WIFI, SR_HOST, SR_MYCALL, SR_MYGRID, SR_ROT, SR_WF, SR_SPAN, SR_IQINV, SR_PEAK,
#if HPSDR_OK
           SR_AVG, SR_AGCT, SR_CAT,
#endif
           SR_WFBLK, SR_WFCON, SR_BPLAN,
           SR_UNITS, SR_POTA, SR_CLUSTER, SR_SWRMAX, SR_BGUARD, SR_BRIGHT, SR_DIM, SR_NIGHT, SR_SOLAR,
           SR_AUDIO, SR_VOL, SR_WKNOB, SR_USBPWR, SR_KNOB,
#if HPSDR_OK
           SR_EQLO, SR_EQMID, SR_EQHI, SR_VOX, SR_VOXHANG, SR_MON,          // transmit
           SR_KEYIN, SR_SIDE, SR_HANG, SR_TUNEPWR, SR_AMPOC, SR_AMPDLY,
#endif
           SR_FW, SR_POWER, SR_RESET, SR_COUNT };
const int SR_PER_COL = 6, SR_PER_PAGE = 12, SR_PAGES = (SR_COUNT + SR_PER_PAGE - 1) / SR_PER_PAGE;
const int CELL_W = (W - 48) / 2, CELL_H = 88;
int setupPg = 0;
uint32_t resetArmed = 0, fwArmed = 0;

R cellR(int i) {                          // i: row index on this page
  int col = i / SR_PER_COL, row = i % SR_PER_COL;
  return {16 + col * (CELL_W + 16), TITLE_H + 12 + row * (CELL_H + 8), CELL_W, CELL_H};
}

const char* rowName(int r) {
  static const char* N[SR_COUNT] = {"Wi-Fi network", HPSDR_OK ? "Radio address" : "jeSDR address", "My call", "My grid", "Rotation", "Waterfall", "Span", "Flip IQ",
    "Peak hold",
#if HPSDR_OK
    "Averaging", "AGC threshold", "CAT server",
#endif
    "Waterfall black level", "Waterfall contrast", "Band plan", "Distance", "POTA spots",
    "Spot cluster", "SWR guard", "Band guard", "Brightness", "Dim after", "Night theme", "Solar data",
    "Speaker", "Speaker volume", "Tuning knob", "USB-A port", "USB knob",
#if HPSDR_OK
    "TX EQ low (250 Hz)", "TX EQ mid (1.2 kHz)", "TX EQ high (2.5 kHz)", "VOX", "VOX delay", "TX monitor",
    "HL2 key input", "CW sidetone", "CW break-in delay", "TUNE power", "Amplifier keying", "Amplifier delay",
#endif
    "Firmware", "Power", "Reset settings"};
  return N[r];
}

String rowValue(int r, uint16_t& col) {
  col = TEXT;
  switch (r) {
    case SR_WIFI:
      if (!wifiConfigured()) { col = AMBER; return "not set: tap to choose"; }
      if (WiFi.status() == WL_CONNECTED) { col = GREEN; return S.ssid + "  " + WiFi.localIP().toString(); }
      col = AMBER; return S.ssid + "  (connecting)";
    case SR_HOST:   if (S.radio == RADIO_HPSDR1 && !S.host.length()) { col = DIM; return "found on the network"; }
                    return S.host;
    case SR_MYCALL:
      if (!myCall[0]) { col = AMBER; return macrosLoaded ? "not set: tap to enter" : "--"; }
      return myCall;
    case SR_MYGRID:
      if (!myGrid[0]) { col = AMBER; return macrosLoaded ? "not set: tap to enter" : "--"; }
      if (!gridValid(myGrid)) col = AMBER;
      return myGrid;
    case SR_ROT:    return S.rot == 1 ? "Landscape" : "Landscape flipped";
    case SR_WF:     return S.wf ? "On" : "Off";
    case SR_SPAN:   return String(SPANS[S.spanIdx] / 1000) + " kHz";
    case SR_IQINV:  return S.inv ? "On" : "Off";
    case SR_PEAK:   return PEAK_S[S.peakIdx] ? String(PEAK_S[S.peakIdx]) + " s" : String("Off");
#if HPSDR_OK
    case SR_AGCT: return String(S.agcThrHp) + " dB most gain" + (S.agcThrHp >= 100 ? "" : " (weak signals quieter)");
    case SR_CAT:
      if (!S.catHp) { col = DIM; return "Off"; }
      col = GREEN; return String("On: ") + WiFi.localIP().toString() + ":4532, Hamlib's NET rigctl" + catClients();
    case SR_AVG: {
      static const char* const A[4] = {"Off (each row as it comes)", "Low", "Medium", "High (steadiest)"};
      return A[S.avgHp & 3];
    }
#endif
    case SR_WFBLK:  return (WF_BLACK[S.wfBlk] > 0 ? "+" : "") + String(WF_BLACK[S.wfBlk]) + " dB";
    case SR_WFCON:  return WF_CON_NAME[S.wfCon];
    case SR_BPLAN:
      if (S.bandPlan == 0) return "Off";
      if (S.bandPlan == 1) return "Auto (Region " + String(regionFromGrid(myGrid)) + ")";
      return "Region " + String(S.bandPlan - 1);
    case SR_UNITS:  return S.miles ? "Miles" : "Kilometers";
    case SR_POTA:   return S.pota ? "On" : "Off";
    case SR_CLUSTER: return CLUSTER_NAME[S.cluster];
    case SR_SWRMAX: {
      if (!S.swrMax) return "Off";
      char b[24];
      snprintf(b, sizeof b, "Stop above %.1f", SWR_LIMIT[S.swrMax]);
      return b;
    }
    case SR_BGUARD: return S.bandGuard ? "On" : "Off";
    case SR_BRIGHT: return String(BRIGHT_PCT[S.bright]) + "%";
    case SR_DIM:    return S.dim ? String(DIM_MIN[S.dim]) + " min without a touch" : String("Never");
    case SR_NIGHT:  return S.night ? "On" : "Off";
    case SR_SOLAR:  return S.solar ? "On" : "Off";
    case SR_AUDIO:
      if (!S.audio) return "Off";
      col = webAudioPlaying() ? GREEN : AMBER;
      return String("On  (") + webAudioStatus() + ")";
    case SR_VOL:    return String(S.vol) + "%,  data modes " + String(S.volDig) + "%";
    case SR_WKNOB:
      if (!S.knob) { col = DIM; return "Off (a KY-040 on ExtPort1)"; }
      if (strncmp(knobMsg, "on:", 3)) col = AMBER;
      return knobMsg[0] ? String(knobMsg) : String("On");
    case SR_USBPWR:
      if (!S.usbPwr) { col = DIM; return "Off (saves power and heat)"; }
#if HPSDR_OK
      if (ue::present()) { col = ue::linkUp() ? GREEN : AMBER; return String("Ethernet adapter ") + ue::infoText(); }
      col = GREEN; return "On (USB knob, keyboard, mouse or Ethernet adapter)";
#else
      col = GREEN; return "On (USB knob, keyboard or mouse)";
#endif
    case SR_KNOB:   return S.usbDiv == 1 ? "1 step a report" : String(S.usbDiv) + " reports a step (tap if it jumps or lags)";
#if HPSDR_OK
    case SR_EQLO: case SR_EQMID: case SR_EQHI: {
      int v = S.eqHp[r - SR_EQLO];
      if (!v) { col = DIM; return "0 dB (flat)"; }
      char b[16]; snprintf(b, sizeof b, "%+d dB", v); return b;
    }
    case SR_VOX:
      if (!S.voxHp) { col = DIM; return "Off"; }
      col = GREEN; return String("On, sensitivity ") + S.voxHp + " of 5 (the speaker can't trip it)";
    case SR_VOXHANG: return String(S.voxHangHp) + " ms after speech";
    case SR_MON:
      if (!S.monHp) { col = DIM; return "Off"; }
      return String(S.monHp) + "% (headphones: the speaker feeds back)";
    case SR_KEYIN: {
      static const char* const K[4] = {"Off", "Straight key", "Iambic paddles", "Iambic paddles, reversed"};
      if (!S.keyHp) col = DIM;
      return S.keyHp ? String(K[S.keyHp]) + " (and its PTT)" : String(K[0]);
    }
    case SR_SIDE:
      if (!S.sideHp) { col = DIM; return "Off"; }
      return String(S.sideHp) + "%, 700 Hz";
    case SR_HANG:    return String(S.hangHp) + " ms (semi break-in)";
    case SR_TUNEPWR: return String(S.tunePwrHp) + "% of full drive";
    case SR_AMPOC:
      if (!S.ampOcHp) { col = DIM; return "Off"; }
      col = AMBER; return String("Open collector ") + S.ampOcHp + " (not with the N2ADR filter board)";
    case SR_AMPDLY:  return String(S.ampDlyHp) + " ms before RF";
#endif
    case SR_FW:
      if (otaState == OTA_AVAIL) { col = GREEN; return String("v") + otaRemote + (fwArmed && millis() - fwArmed < 5000 ? ": tap again" : ": tap to install"); }
      col = DIM;
      return String("v") + FW_VERSION + (otaMsg[0] ? String("  ") + otaMsg : String("  tap to check"));
    case SR_POWER:  col = DIM; return "battery, power off, restart";
    case SR_RESET:  col = RED; return resetArmed && millis() - resetArmed < 4000 ? "tap again to erase everything" : "tap twice";
  }
  return "";
}

void drawSetupCell(int r) {
  int i = r - setupPg * SR_PER_PAGE;
  if (i < 0 || i >= SR_PER_PAGE) return;
  R c = cellR(i);
  tft.fillRoundRect(c.x, c.y, c.w, c.h, 12, PANEL);
  tft.drawRoundRect(c.x, c.y, c.w, c.h, 12, EDGE);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(top_left);
  tft.setTextColor(r == SR_RESET ? RED : DIM, PANEL);
  tft.drawString(rowName(r), c.x + 18, c.y + 8);
  uint16_t col;
  String v = rowValue(r, col);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  while (v.length() > 1 && tft.textWidth(v.c_str()) > c.w - 36) v.remove(v.length() - 1);
  tft.setTextDatum(bottom_left);
  tft.setTextColor(col, PANEL);
  tft.drawString(v.c_str(), c.x + 18, c.y + c.h - 10);
}
void drawSetupRow(int r) { drawSetupCell(r); }

void drawSetup() {
  page = PG_SETUP;
  tft.startWrite();
  tft.fillScreen(BG);
  char t[24];
  snprintf(t, sizeof t, "SETUP %d/%d", setupPg + 1, SR_PAGES);
  drawTitle(t, setupPg == SR_PAGES - 1 ? "First" : "More");
  for (int r = setupPg * SR_PER_PAGE; r < min((int)SR_COUNT, (setupPg + 1) * SR_PER_PAGE); r++) drawSetupCell(r);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(bottom_center);
  tft.setTextColor(DIM, BG);
  tft.drawString("Spot and cluster hosts, macros and settings backup are on the display's web page.", W / 2, H - 8);
  tft.endWrite();
}

void onSetupPress(int x, int y) {
  if (hitBack(x, y)) { saveSettings(); drawAll(); return; }
  if (hitRight(x, y)) { setupPg = (setupPg + 1) % SR_PAGES; drawSetup(); return; }
  for (int i = 0; i < SR_PER_PAGE; i++) {
    if (!inR(cellR(i), x, y)) continue;
    int r = setupPg * SR_PER_PAGE + i;
    if (r >= SR_COUNT) return;
    switch (r) {
      case SR_WIFI:    scanWifi(); return;
      case SR_HOST:    showKeys(KB_HOST, S.radio == RADIO_HPSDR1 ? "The radio's IP (empty: find it on the network)" : "jeSDR's address (IP or host name)", S.host); return;
      case SR_MYCALL:  showKeys(KB_MYCALL, "Your call sign (jeSDR's MYCALL: the log, macros and FT8 use it)", myCall); return;
      case SR_MYGRID:  showKeys(KB_MYGRID, "Your grid square, 4 or 6 characters (e.g. EN52 or EN52wa)", myGrid); return;
      case SR_ROT:
        S.rot = S.rot == 1 ? 3 : 1;
        M5.Display.setRotation(S.rot);
        saveSettings();
        drawSetup();
        return;
      case SR_WF:      S.wf = !S.wf; updateIqWanted(); break;
      case SR_SPAN:    S.spanIdx = nextSpan(S.spanIdx); break;
      case SR_IQINV:   S.inv = !S.inv; break;
      case SR_PEAK:    S.peakIdx = (S.peakIdx + 1) % 5; break;
#if HPSDR_OK
      case SR_AVG:     S.avgHp = (S.avgHp + 1) % 4; break;
      case SR_AGCT:    S.agcThrHp = S.agcThrHp >= 120 ? 60 : S.agcThrHp + 10; break;
      case SR_CAT:     S.catHp = !S.catHp; catEnable(S.catHp); break;
#endif
      case SR_WFBLK:   S.wfBlk = (S.wfBlk + 1) % 6; break;
      case SR_WFCON:   S.wfCon = (S.wfCon + 1) % 4; break;
      case SR_BPLAN:   S.bandPlan = (S.bandPlan + 1) % 5; break;
      case SR_UNITS:   S.miles = !S.miles; break;
      case SR_POTA:    S.pota = !S.pota; spotRestart = true; break;
      case SR_CLUSTER:
        S.cluster = (S.cluster + 1) % 5;
        if (S.cluster == 4 && !S.clusterHost.length()) S.cluster = 0;   // Custom needs a host (web page)
        spotRestart = true;
        break;
      case SR_SWRMAX:  S.swrMax = (S.swrMax + 1) % 4; break;
      case SR_BGUARD:  S.bandGuard = !S.bandGuard; break;
      case SR_BRIGHT:  S.bright = (S.bright + 1) % 4; M5.Display.setBrightness(brightLevel()); break;
      case SR_DIM:     S.dim = (S.dim + 1) % (int)(sizeof DIM_MIN / sizeof DIM_MIN[0]); lastTouchAt = millis(); break;
      case SR_NIGHT:   S.night = !S.night; applyNightT5(S.night); saveSettings(); drawSetup(); return;
      case SR_SOLAR:   S.solar = !S.solar; if (S.solar) solarWant = true; break;
      case SR_AUDIO:   S.audio = !S.audio; if (S.audio) webAudioBegin(); break;
      case SR_VOL:     spkVol() = spkVol() >= 100 ? 0 : (spkVol() + 10) / 10 * 10; spkApply(); break;
      case SR_WKNOB:   drawKnobT5(); return;
      case SR_USBPWR:  S.usbPwr = !S.usbPwr; ::uk::setPower(S.usbPwr); break;
      case SR_KNOB:    S.usbDiv = S.usbDiv >= 3 ? 1 : S.usbDiv + 1; break;
#if HPSDR_OK
      case SR_EQLO: case SR_EQMID: case SR_EQHI: {
        int8_t& v = S.eqHp[r - SR_EQLO];
        v = v >= 12 ? -12 : v + 3;
        break;
      }
      case SR_VOX:     S.voxHp = (S.voxHp + 1) % 6; break;
      case SR_VOXHANG: { static const uint16_t V[] = {250, 500, 750, 1000, 1500, 2000}; int i = 0; while (i < 6 && V[i] <= S.voxHangHp) i++; S.voxHangHp = V[i % 6]; break; }
      case SR_MON:     S.monHp = S.monHp >= 100 ? 0 : S.monHp + 25; break;
      case SR_KEYIN:   S.keyHp = (S.keyHp + 1) % 4; break;
      case SR_SIDE:    { static const uint8_t V[] = {0, 10, 20, 30, 50, 70, 100}; int i = 0; while (i < 7 && V[i] <= S.sideHp) i++; S.sideHp = V[i % 7]; break; }
      case SR_HANG:    { static const uint16_t V[] = {100, 200, 300, 500, 800, 1000}; int i = 0; while (i < 6 && V[i] <= S.hangHp) i++; S.hangHp = V[i % 6]; break; }
      case SR_TUNEPWR: { static const uint8_t V[] = {10, 25, 50, 75, 100}; int i = 0; while (i < 5 && V[i] <= S.tunePwrHp) i++; S.tunePwrHp = V[i % 5]; break; }
      case SR_AMPOC:   S.ampOcHp = (S.ampOcHp + 1) % 8; break;
      case SR_AMPDLY:  { static const uint8_t V[] = {10, 20, 30, 50, 100}; int i = 0; while (i < 5 && V[i] <= S.ampDlyHp) i++; S.ampDlyHp = V[i % 5]; break; }
#endif
      case SR_FW:
        if (otaState == OTA_CHECKING || otaState == OTA_RUNNING) break;
        if (otaState == OTA_AVAIL) {
          if (fwArmed && millis() - fwArmed < 5000) { fwArmed = 0; otaInstallReq = true; }
          else fwArmed = millis();
        } else if (WiFi.status() == WL_CONNECTED) { otaCheckReq = true; otaSetState(OTA_CHECKING, "checking..."); }
        break;
      case SR_POWER:   drawPowerT5(); return;
      case SR_RESET:
        if (resetArmed && millis() - resetArmed < 4000) resetAllSettings();
        resetArmed = millis();
        break;
    }
    saveSettings();
    tft.startWrite(); drawSetupCell(r); tft.endWrite();
    return;
  }
}

// ---- Tuning knob: a KY-040 (or similar) rotary encoder wired to ExtPort1 ----
enum KnobRow { KR_ON, KR_A, KR_B, KR_SW, KR_DIV, KR_REV, KR_COUNT };
int knobPinRow = KR_A;                     // the pin the keypad is filling

String knobRowValue(int r, uint16_t& col) {
  col = TEXT;
  auto pin = [&](int8_t p) -> String { if (p < 0) { col = DIM; return String("not connected"); } return String("GPIO ") + p; };
  switch (r) {
    case KR_ON:  if (!S.knob) col = DIM; return S.knob ? "On" : "Off";
    case KR_A:   return pin(S.knA);
    case KR_B:   return pin(S.knB);
    case KR_SW:  return pin(S.knSw);
    case KR_DIV: { static const char* const D[] = {"4 (most encoders)", "2", "1"}; return D[S.knDiv % 3]; }
    case KR_REV: return S.knRev ? "On" : "Off";
  }
  return "";
}

void drawKnobT5() {
  page = PG_KNOB;
  static const char* const N[KR_COUNT] = {"Knob", "Pin A (CLK)", "Pin B (DT)", "Button (SW)", "Steps per click", "Reverse"};
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Tuning knob", "Defaults");
  for (int r = 0; r < KR_COUNT; r++) {
    R c = cellR(r);
    tft.fillRoundRect(c.x, c.y, c.w, c.h, 12, PANEL);
    tft.drawRoundRect(c.x, c.y, c.w, c.h, 12, EDGE);
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextDatum(top_left);
    tft.setTextColor(DIM, PANEL);
    tft.drawString(N[r], c.x + 18, c.y + 8);
    uint16_t col;
    String v = knobRowValue(r, col);
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextDatum(bottom_left);
    tft.setTextColor(col, PANEL);
    tft.drawString(v.c_str(), c.x + 18, c.y + c.h - 10);
  }
  // the right column: what the knob is doing, and how to wire it
  R h = cellR(SR_PER_COL);
  int x = h.x + 6, y = h.y + 4;
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextDatum(top_left);
  bool ok = !strncmp(knobMsg, "on:", 3);
  tft.setTextColor(!S.knob ? DIM : (ok ? GREEN : AMBER), BG);
  tft.drawString(!S.knob ? "Off" : (knobMsg[0] ? knobMsg : "starting..."), x, y);
  static const char* const HELP[] = {
    "A rotary encoder such as a KY-040 on the ExtPort1",
    "terminal block: CLK to G49, DT to G50, SW to G1,",
    "+ to 3V3 and GND to GND.",
    "",
    "Turn to tune, or to adjust an open control. Press for",
    "the next tuning step, hold to lock the VFO.",
    "",
    "Tap a pin to change it (-1 = not connected);",
    "Defaults puts back G49, G50 and G1.",
    "If each click moves two or four steps, lower",
    "\"Steps per click\". Reverse turns it the other way."};
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextColor(TEXT, BG);
  for (unsigned i = 0; i < sizeof HELP / sizeof HELP[0]; i++) tft.drawString(HELP[i], x, y + 56 + i * 30);
  tft.endWrite();
}

void knobApply() { saveSettings(); knobBegin(); drawKnobT5(); }

void knobPinDone(const String& t) {
  String v = t;
  v.trim();
  int p = v.length() ? v.toInt() : -1;
  if (p < -1 || p > 54) p = -1;
  if (knobPinRow == KR_A) S.knA = p; else if (knobPinRow == KR_B) S.knB = p; else S.knSw = p;
  knobApply();
}

void onKnobPress(int x, int y) {
  if (hitBack(x, y)) { drawSetup(); return; }
  if (hitRight(x, y)) { S.knA = KNOB_A; S.knB = KNOB_B; S.knSw = KNOB_SW; S.knDiv = 0; S.knRev = false; knobApply(); return; }
  for (int r = 0; r < KR_COUNT; r++) {
    if (!inR(cellR(r), x, y)) continue;
    switch (r) {
      case KR_ON:  S.knob = !S.knob; break;
      case KR_A: case KR_B: case KR_SW: {
        knobPinRow = r;
        int8_t cur = r == KR_A ? S.knA : (r == KR_B ? S.knB : S.knSw);
        static const char* const P[] = {"", "Pin A (CLK): GPIO number (ExtPort1 default 49)", "Pin B (DT): GPIO number (default 50)",
                                        "Button (SW): GPIO number (default 1, -1 = none)"};
        showKeys(KB_KNPIN, P[r], String(cur));
        return;
      }
      case KR_DIV: S.knDiv = (S.knDiv + 1) % 3; break;
      case KR_REV: S.knRev = !S.knRev; break;
    }
    knobApply();
    return;
  }
}

void setupPoll() {                         // once a second while SETUP shows
  static int last = -1;
  if (page != PG_SETUP) return;
  tft.startWrite();
  if ((int)WiFi.status() != last) { last = (int)WiFi.status(); drawSetupCell(SR_WIFI); }
  if (S.audio) drawSetupCell(SR_AUDIO);
  if (resetArmed && millis() - resetArmed > 4000 && millis() - resetArmed < 5200) drawSetupCell(SR_RESET);
  if (fwArmed && millis() - fwArmed > 5000 && millis() - fwArmed < 6200) drawSetupCell(SR_FW);
  tft.endWrite();
}

// ---------------- band and mode sheets ----------------
const int SH_COLS_B = 4, SH_COLS_M = 5, SH_H = 110, SH_GAP = 14;
R sheetCell(int i, int cols) {
  int w = (W - 32 - (cols - 1) * SH_GAP) / cols;
  return {16 + (i % cols) * (w + SH_GAP), TITLE_H + 24 + (i / cols) * (SH_H + SH_GAP), w, SH_H};
}
void drawSheetCell(const R& r, const char* big, const char* small, bool cur) {
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 14, cur ? ACCENT : PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 14, cur ? ACCENT : EDGE);
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(cur ? BG : TEXT, cur ? ACCENT : PANEL);
  tft.drawString(big, r.x + r.w / 2, r.y + (small ? r.h / 2 - 12 : r.h / 2));
  if (small) {
    tft.setFont(&fonts::FreeSans12pt7b);
    tft.setTextColor(cur ? BG : DIM, cur ? ACCENT : PANEL);
    tft.drawString(small, r.x + r.w / 2, r.y + r.h - 22);
  }
}
void showBandSheet() {
  page = PG_BAND;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Band", nullptr);
  int cur = bandIndex(rig.freq);
  for (int i = 0; i < NBANDS; i++) {
    char f[16];
    snprintf(f, sizeof f, "%.3f", bandMem[i] / 1e6);
    drawSheetCell(sheetCell(i, SH_COLS_B), BANDS[i].name, f, i == cur);
  }
  tft.endWrite();
}
void showModeSheet() {
  page = PG_MODE;
  tft.startWrite();
  tft.fillScreen(BG);
  drawTitle("Mode", nullptr);
  const char* cur = curMode();
  for (int i = 0; i < NMODES; i++) drawSheetCell(sheetCell(i, SH_COLS_M), modeLabel(MODES[i]), nullptr, !strcmp(cur, MODES[i]));
  tft.endWrite();
}
// a band chosen. HPSDR: band stacking, three places per band (frequency and mode); choosing the
// band it's on moves to the next of them. The place it leaves keeps where it was.
void bandSelect(int b) {
  if (locked || b < 0 || b >= NBANDS) return;
  if (!hpsdrMode() || b >= 9) { setFreq(bandMem[b]); return; }
  int cur = bandIndex(rig.freq);
  if (cur >= 0 && cur < 9) {
    auto& e = S.bstk[cur][S.bidx[cur]];
    e.hz = rig.freq;
    strncpy(e.mode, curMode(), sizeof e.mode - 1); e.mode[sizeof e.mode - 1] = 0;
  }
  if (cur == b) S.bidx[b] = (S.bidx[b] + 1) % 3;
  auto& e = S.bstk[b][S.bidx[b]];
  if (!e.hz) {                                    // not used yet: SSB, CW, then the FT8 frequency
    static const uint32_t FT8[9] = {3573000, 5357000, 7074000, 10136000, 14074000, 18100000, 21074000, 24915000, 28074000};
    int k = S.bidx[b];
    e.hz = k == 0 ? BANDS[b].def : (k == 1 ? BANDS[b].lo + 30000 : FT8[b]);
    strcpy(e.mode, k == 1 ? "CW" : (k == 2 ? "DIGI" : (BANDS[b].def < 10000000 && b != 1 ? "LSB" : "USB")));
  }
  setFreq(e.hz);
  if (strcmp(e.mode, curMode())) setMode(e.mode);
  volSaveAt = millis();
  char n[48];
  snprintf(n, sizeof n, "%s  %d of 3: tap %s again for the next", BANDS[b].name, S.bidx[b] + 1, BANDS[b].name);
  showNote(n);
}

void onSheetPress(int x, int y) {
  if (hitBack(x, y)) { drawAll(); return; }
  bool band = page == PG_BAND;
  int n = band ? NBANDS : NMODES, cols = band ? SH_COLS_B : SH_COLS_M;
  for (int i = 0; i < n; i++) {
    if (!inR(sheetCell(i, cols), x, y)) continue;
    if (band) bandSelect(i);
    else setMode(MODES[i]);
    drawAll();
    return;
  }
}

// a tap anywhere while a full-screen page shows
bool setupPress(int x, int y) {
  switch (page) {
    case PG_BAND: case PG_MODE: onSheetPress(x, y); return true;
    case PG_SETUP: onSetupPress(x, y); return true;
    case PG_KNOB:  onKnobPress(x, y); return true;
    case PG_WIFI:  onWifiPress(x, y); return true;
    case PG_KEYS:  onKeysPress(x, y); return true;
    default:       return screensPress(x, y);
  }
}
}  // namespace t5
