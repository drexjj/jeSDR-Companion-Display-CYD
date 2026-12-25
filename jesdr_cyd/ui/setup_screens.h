// Setup screens, Wi-Fi list, keyboard, calibration, logging programs (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Setup screens: title bar, settings list, Wi-Fi list, keyboard
// ============================================================================
const int TITLE_H = 34;

bool inRect(int x, int y, const Rect& r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

void drawTitleBar(const char* title, const char* left, const char* right) {
  tft.fillRect(0, 0, L.W, TITLE_H, C_PANEL);
  tft.drawFastHLine(0, TITLE_H - 1, L.W, C_EDGE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(title, L.W / 2, TITLE_H / 2, 2);
  if (left) {
    tft.drawRoundRect(3, 4, 64, TITLE_H - 8, 5, C_ACCENT);
    tft.setTextColor(C_ACCENT, C_PANEL);
    tft.drawString(left, 35, TITLE_H / 2, 2);
  }
  if (right) {
    tft.drawRoundRect(L.W - 67, 4, 64, TITLE_H - 8, 5, C_ACCENT);
    tft.setTextColor(C_ACCENT, C_PANEL);
    tft.drawString(right, L.W - 35, TITLE_H / 2, 2);
  }
}

// ----- settings list (several pages) -----
enum SetupRow { R_SSID, R_PASS, R_HOST, R_MYCALL, R_MYGRID, R_ROT, R_CAL, R_INV, R_SWAP, R_WF, R_SPAN, R_IQINV,
                R_PEAK, R_WFBLK, R_WFCON, R_BPLAN, R_UNITS, R_POTA, R_CLUSTER, R_SWRMAX, R_BGUARD, R_BRIGHT, R_DIM, R_NIGHT, R_SOLAR, R_KNOB, R_AUDIO, R_VOL, R_FW, R_RESET, R_COUNT };
// rows shown, in order (color inversion and red/blue swap only exist on SPI panels)
#if HAL_PANEL_OPTS
const uint8_t SETUP_ORDER[] = {R_SSID, R_PASS, R_HOST, R_MYCALL, R_MYGRID, R_ROT, R_CAL, R_INV, R_SWAP, R_WF, R_SPAN, R_IQINV,
                               R_PEAK, R_WFBLK, R_WFCON, R_BPLAN, R_UNITS, R_POTA, R_CLUSTER, R_SWRMAX, R_BGUARD, R_BRIGHT, R_DIM, R_NIGHT, R_SOLAR, R_KNOB, R_FW, R_RESET};
#else
const uint8_t SETUP_ORDER[] = {R_SSID, R_PASS, R_HOST, R_MYCALL, R_MYGRID, R_ROT, R_CAL, R_WF, R_SPAN, R_IQINV,
                               R_PEAK, R_WFBLK, R_WFCON, R_BPLAN, R_UNITS, R_POTA, R_CLUSTER, R_SWRMAX, R_BGUARD, R_BRIGHT, R_DIM, R_NIGHT, R_SOLAR, R_KNOB,
#if defined(HAL_AUDIO_TAB5)
                               R_AUDIO, R_VOL,
#endif
                               R_FW, R_RESET};
#endif
const int SETUP_N = sizeof(SETUP_ORDER);
const int SETUP_PER_PAGE = 6;
const int SETUP_PAGES = (SETUP_N + SETUP_PER_PAGE - 1) / SETUP_PER_PAGE;
int setupPage = 0;
bool netDirty = false;
uint32_t resetArmedAt = 0;

int setupRowH()  { return (L.H - TITLE_H) / SETUP_PER_PAGE; }
int setupFirst() { return setupPage * SETUP_PER_PAGE; }
int setupLast()  { return min(SETUP_N, setupFirst() + SETUP_PER_PAGE); }
int setupPos(int r) {
  for (int i = 0; i < SETUP_N; i++) if (SETUP_ORDER[i] == r) return i;
  return -1;
}

const char* setupLabel(int r) {
  static const char* LABELS[R_COUNT] = {"Wi-Fi network", "Password", "Radio IP", "My call", "My grid", "Rotation", "Calibrate touch",
                                        "Invert colors", "Swap red/blue", "Waterfall", "Span", "Flip IQ",
                                        "Peak hold", "WF black level", "WF contrast", "Band plan", "Distance",
                                        "POTA spots", "Spot cluster", "SWR guard", "Band guard", "Brightness", "Dim after", "Night theme", "Solar data", "Tuning knob", "Speaker", "Speaker volume", "Firmware",
                                        "Reset settings"};
  return LABELS[r];
}

String setupValue(int r) {
  switch (r) {
    case R_SSID:  return wifiConfigured() ? S.ssid : String("(not set)");
    case R_PASS:  return S.pass.length() ? String("********") : String("(none)");
    case R_HOST:  return S.host;
    case R_MYCALL: return myCall[0] ? String(myCall) : String(macrosLoaded ? "(not set)" : "--");
    case R_MYGRID: return myGrid[0] ? String(myGrid) : String(macrosLoaded ? "(not set)" : "--");
    case R_ROT:   return rotName(S.rot);
    case R_CAL:   return S.calValid ? "custom" : "default";
    case R_INV:   return S.invert ? "On" : "Off";
    case R_SWAP:  return S.swapRB ? "On" : "Off";
    case R_WF:    return S.wf ? "On" : "Off";
    case R_SPAN:  return String(SPANS[S.spanIdx] / 1000) + " kHz";
    case R_IQINV: return S.inv ? "On" : "Off";
    case R_PEAK:  return PEAK_S[S.peakIdx] ? String(PEAK_S[S.peakIdx]) + " s" : String("Off");
    case R_WFBLK: return (WF_BLACK[S.wfBlk] > 0 ? "+" : "") + String(WF_BLACK[S.wfBlk]) + " dB";
    case R_WFCON: return WF_CON_NAME[S.wfCon];
    case R_BPLAN:
      if (S.bandPlan == 0) return "Off";
      if (S.bandPlan == 1) return "Auto (Region " + String(regionFromGrid(myGrid)) + ")";
      return "Region " + String(S.bandPlan - 1);
    case R_UNITS: return S.miles ? "Miles" : "Kilometers";
    case R_POTA:  return S.pota ? "On" : "Off";
    case R_CLUSTER: return CLUSTER_NAME[S.cluster];
    case R_SWRMAX: {
      if (!S.swrMax) return "Off";
      char b[20];
      snprintf(b, sizeof b, "Stop above %.1f", SWR_LIMIT[S.swrMax]);
      return String(b);
    }
    case R_BGUARD: return S.bandGuard ? "On" : "Off";
    case R_BRIGHT: return String(BRIGHT_PCT[S.bright]) + "%";
    case R_DIM:    return S.dim ? String(DIM_MIN[S.dim]) + " min" : String("Never");
    case R_NIGHT:  return S.night ? "On" : "Off";
    case R_SOLAR:  return S.solar ? "On" : "Off";
    case R_KNOB:   return knobRowText();
    case R_AUDIO:  return S.audio ? String(webAudioStatus()) : String("Off");
    case R_VOL:    return String(S.vol) + "%";
    case R_FW:     return otaRowText();
    case R_RESET: return (resetArmedAt && millis() - resetArmedAt < 4000) ? "Tap again" : "";
  }
  return "";
}

void drawSetupStatus() {
  String st;
  uint16_t col = C_DIM;
  if (DEMO_MODE) st = "demo mode";
  else if (WiFi.status() == WL_CONNECTED) { st = WiFi.localIP().toString(); col = C_GREEN; }
  else st = wifiConfigured() ? "connecting" : "no Wi-Fi";
  int x0 = 70, w = L.W - 140;
  tft.fillRect(x0, 2, w, TITLE_H - 4, C_PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  char t[16];
  snprintf(t, sizeof t, "SETUP %d/%d", setupPage + 1, SETUP_PAGES);
  tft.drawString(t, L.W / 2, 11, 2);
  tft.setTextColor(col, C_PANEL);
  tft.drawString(fitText(st, w, 1), L.W / 2, 26, 1);
}

void drawSetupRow(int r) {
  int pos = setupPos(r);
  if (pos < setupFirst() || pos >= setupLast()) return;
  int rh = setupRowH();
  int y = TITLE_H + (pos - setupFirst()) * rh;
  tft.fillRect(0, y, L.W, rh, C_BG);
  tft.drawFastHLine(0, y + rh - 1, L.W, C_GRID);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(r == R_RESET ? C_RED : C_DIM, C_BG);
  int lw = tft.drawString(setupLabel(r), 8, y + rh / 2, 2);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(r == R_RESET ? C_RED : C_TEXT, C_BG);
  tft.drawString(fitText(setupValue(r), L.W - lw - 34, 2), L.W - 20, y + rh / 2, 2);
  tft.setTextColor(C_EDGE, C_BG);
  tft.drawString(">", L.W - 6, y + rh / 2, 2);
}

void showSetup() {
  screen = SCR_SETUP;
  tft.fillScreen(C_BG);
  drawTitleBar("", "Done", setupPage == SETUP_PAGES - 1 ? "Back" : "More");
  drawSetupStatus();
  for (int p = setupFirst(); p < setupLast(); p++) drawSetupRow(SETUP_ORDER[p]);
  if (L.H - TITLE_H > SETUP_PER_PAGE * setupRowH()) {}   // leftover pixels stay background
}

// ----- Wi-Fi list -----
const int MAX_NETS = 12;
String netSsid[MAX_NETS];
int netRssi[MAX_NETS];
bool netOpen[MAX_NETS];
int netCount = 0;
String pendingSsid;

int wifiRowH() { return 32; }
int wifiRows() { return (L.H - TITLE_H) / wifiRowH(); }

void drawWifiList() {
  tft.fillRect(0, TITLE_H, L.W, L.H - TITLE_H, C_BG);
  int rh = wifiRowH();
  int shown = min(netCount, wifiRows() - 1);
  for (int i = 0; i <= shown; i++) {
    int y = TITLE_H + i * rh;
    tft.drawFastHLine(0, y + rh - 1, L.W, C_GRID);
    tft.setTextDatum(ML_DATUM);
    if (i == shown) {
      tft.setTextColor(C_ACCENT, C_BG);
      tft.drawString("Other network...", 8, y + rh / 2, 2);
      break;
    }
    bool current = netSsid[i] == S.ssid && WiFi.status() == WL_CONNECTED;
    tft.setTextColor(current ? C_GREEN : C_TEXT, C_BG);
    tft.drawString(fitText(netSsid[i], L.W - 70, 2), 8, y + rh / 2, 2);
    // signal bars
    int bars = netRssi[i] > -55 ? 4 : netRssi[i] > -65 ? 3 : netRssi[i] > -75 ? 2 : 1;
    int bx = L.W - 30;
    for (int k = 0; k < 4; k++) {
      int bh = 4 + k * 3;
      tft.fillRect(bx + k * 6, y + rh / 2 + 7 - bh, 4, bh, k < bars ? C_ACCENT : C_EDGE);
    }
    if (!netOpen[i]) {                               // small padlock
      int lx = L.W - 46, ly = y + rh / 2 - 2;
      tft.drawRoundRect(lx + 1, ly - 6, 6, 8, 3, C_DIM);
      tft.fillRect(lx, ly, 8, 7, C_DIM);
    }
  }
  if (netCount == 0) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString("No networks found - tap Scan", L.W / 2, L.H - 30, 2);
  }
}

void scanWifi() {
  tft.fillRect(0, TITLE_H, L.W, L.H - TITLE_H, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("Scanning...", L.W / 2, L.H / 2, 2);

  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  if (n < 0) { WiFi.disconnect(); delay(100); n = WiFi.scanNetworks(); }
  netCount = 0;
  for (int i = 0; i < n && netCount < MAX_NETS; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    int dup = -1;
    for (int k = 0; k < netCount; k++) if (netSsid[k] == s) dup = k;
    if (dup >= 0) { if (WiFi.RSSI(i) > netRssi[dup]) netRssi[dup] = WiFi.RSSI(i); continue; }
    netSsid[netCount] = s;
    netRssi[netCount] = WiFi.RSSI(i);
    netOpen[netCount] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    netCount++;
  }
  WiFi.scanDelete();
  for (int a = 0; a < netCount; a++)                // strongest first
    for (int b = a + 1; b < netCount; b++)
      if (netRssi[b] > netRssi[a]) {
        String ts2 = netSsid[a]; netSsid[a] = netSsid[b]; netSsid[b] = ts2;
        int tr = netRssi[a]; netRssi[a] = netRssi[b]; netRssi[b] = tr;
        bool to = netOpen[a]; netOpen[a] = netOpen[b]; netOpen[b] = to;
      }
  if (WiFi.status() != WL_CONNECTED && wifiConfigured()) WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  drawWifiList();
}

void showWifi() {
  screen = SCR_WIFI;
  tft.fillScreen(C_BG);
  drawTitleBar("Wi-Fi", "Back", "Scan");
  scanWifi();
}

// ----- on-screen keyboard -----
const char* KB_ROWS[3][4] = {
  {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._@"},
  {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._@"},
  {"!@#$%^&*()", "`~-_=+[]{}", "\\|;:'\",./?", "<>-_+#%&*@"},
};
const float KB_SPECIAL_U[6] = {1.5f, 1.5f, 3.0f, 1.5f, 1.0f, 1.5f};
const char* KB_SPECIAL[6] = {"Aa", "#+=", "space", "DEL", "ESC", "OK"};
const int KB_TOP = 42;

String kbText, kbTitle;
KeyTarget kbTarget = KT_PASS;
uint8_t kbLayer = 0;

int kbRowH() { return (L.H - KB_TOP) / 5; }
int kbKeyW() { return L.W / 10; }

void drawKbField() {
  tft.fillRect(0, 14, L.W, KB_TOP - 14, C_BG);
  tft.fillRoundRect(2, 15, L.W - 4, 25, 4, C_PANEL);
  tft.drawRoundRect(2, 15, L.W - 4, 25, 4, C_ACCENT);
  String shown = kbText;
  while (shown.length() && textW(tft, shown, 2) > L.W - 20) shown.remove(0, 1);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  int w = tft.drawString(shown, 8, 28, 2);
  tft.fillRect(9 + w, 20, 2, 16, C_ACCENT);         // cursor
}

void drawKbKey(int x, int y, int w, int h, const char* label, bool special) {
  tft.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 4, special ? C_PANEL : C_KEY);
  tft.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 4, C_EDGE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(special ? C_ACCENT : C_TEXT, special ? C_PANEL : C_KEY);
  tft.drawString(label, x + w / 2, y + h / 2, (!special && h >= 40) ? 4 : 2);
}

void drawKeyboard() {
  tft.fillScreen(C_BG);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString(fitText(kbTitle, L.W - 8, 1), 4, 3, 1);
  drawKbField();
  int rh = kbRowH(), kw = kbKeyW();
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 10; c++) {
      char lab[2] = {KB_ROWS[kbLayer][r][c], 0};
      drawKbKey(c * kw, KB_TOP + r * rh, kw, rh, lab, false);
    }
  int x = 0, y = KB_TOP + 4 * rh;
  for (int k = 0; k < 6; k++) {
    int w = (int)(KB_SPECIAL_U[k] * kw);
    if (k == 5) w = L.W - x;
    const char* lab = KB_SPECIAL[k];
    if (k == 0) lab = kbLayer == 1 ? "abc" : "ABC";
    if (k == 1) lab = kbLayer == 2 ? "abc" : "#+=";
    drawKbKey(x, y, w, rh, lab, true);
    x += w;
  }
}

void showKeyboard(KeyTarget target, const String& title, const String& initial) {
  screen = SCR_KEYS;
  kbTarget = target;
  kbTitle = title;
  kbText = initial;
  kbLayer = 0;
  drawKeyboard();
}

void keyboardDone(bool ok) {
  if (kbTarget == KT_LOGF || kbTarget == KT_LOGQ) { logKeysDone(ok, kbTarget, kbText); return; }
  if (!ok) {
    if (kbTarget == KT_DXCALL || kbTarget == KT_RST || kbTarget == KT_MTEXT || kbTarget == KT_FTMACRO) showMacros();
    else if (kbTarget == KT_MEMNAME) showMem();
    else showSetup();
    return;
  }
  kbText.trim();
  switch (kbTarget) {
    case KT_SSID:
      pendingSsid = kbText;
      showKeyboard(KT_PASS, "Password for " + pendingSsid + " (empty = open network)", "");
      return;
    case KT_PASS:
      if (pendingSsid.length()) { S.ssid = pendingSsid; pendingSsid = ""; }
      S.pass = kbText;
      saveSettings();
      startNetwork();
      netDirty = false;
      break;
    case KT_MYCALL:
      if (cleanCall(kbText).length() >= 3) setMyCall(kbText);
      break;
    case KT_MYGRID:
      if (gridValid(cleanGrid(kbText))) setMyGrid(kbText);
      break;
    case KT_HOST:
      if (kbText.length()) S.host = kbText;
      saveSettings();
      startNetwork();
      netDirty = false;
      break;
    case KT_DXCALL:
      kbText.toUpperCase();
      dxCall = kbText;
      showMacros();
      return;
    case KT_RST:
      dxRst = kbText;
      showMacros();
      return;
    case KT_FTMACRO:
      S.ftm[ftEditIdx] = kbText;
      saveSettings();
      showMacros();
      return;
    case KT_MTEXT:
      if (kbText.length()) macroSendText(kbText.c_str());
      showMacros();
      return;
    case KT_LOGF: case KT_LOGQ: return;             // handled above
    case KT_MEMNAME:
      if (memEditIdx >= 0 && kbText.length()) {
        strncpy(mem[memEditIdx].name, kbText.c_str(), sizeof mem[0].name - 1);
        mem[memEditIdx].name[sizeof mem[0].name - 1] = 0;
        saveMems();
      }
      showMem();
      return;
  }
  showSetup();
}

// ----- band and mode picker sheets -----
Rect gridCell(int i, int cols, int rows) {
  int gw = L.W - 4, gh = L.H - TITLE_H - 4;
  int cw = gw / cols, ch = gh / rows;
  Rect r = {(int16_t)(2 + (i % cols) * cw + 2), (int16_t)(TITLE_H + 2 + (i / cols) * ch + 2), (int16_t)(cw - 4), (int16_t)(ch - 4)};
  return r;
}

void drawGridCell(const Rect& r, const char* big, const char* small, bool active, bool enabled) {
  uint16_t fill = active ? C_PASS : C_PANEL;
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, fill);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, active ? C_ACCENT : (enabled ? C_EDGE : C_GRID));
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(!enabled ? C_EDGE : (active ? C_ACCENT : C_TEXT), fill);
  bool sub2 = small && *small;
  int font = textW(tft, big, 4) <= r.w - 8 ? 4 : 2;
  tft.drawString(big, r.x + r.w / 2, r.y + r.h / 2 - (sub2 ? 6 : 0), font);
  if (sub2) {
    tft.setTextColor(C_DIM, fill);
    tft.drawString(small, r.x + r.w / 2, r.y + r.h / 2 + 14, 1);
  }
}

int sheetCols() { return screen == SCR_BAND ? 3 : (L.portrait ? 3 : 5); }
int sheetRows() { return screen == SCR_BAND ? 3 : (L.portrait ? 5 : 3); }

void showBandSheet() {
  screen = SCR_BAND;
  tft.fillScreen(C_BG);
  drawTitleBar("BAND", "Close", nullptr);
  int cur = bandIndex(rig.freq);
  for (int i = 0; i < NBANDS; i++) {
    char f[16];
    snprintf(f, sizeof f, "%.3f", bandMem[i] / 1e6);
    drawGridCell(gridCell(i, sheetCols(), sheetRows()), BANDS[i].name, f, i == cur, true);
  }
}

bool modeAvailable(int i) { return DEMO_MODE || consoleOk || i < FIRST_JE_MODE; }

void showModeSheet() {
  screen = SCR_MODE;
  tft.fillScreen(C_BG);
  drawTitleBar(consoleOk || DEMO_MODE ? "MODE" : "MODE (console off)", "Close", nullptr);
  for (int i = 0; i < NMODES; i++)
    drawGridCell(gridCell(i, sheetCols(), sheetRows()), MODES[i], "", !strcmp(MODES[i], curMode()), modeAvailable(i));
}

void onSheetPress(int x, int y) {
  if (y < TITLE_H) { if (x < 72) showMain(); return; }
  int n = screen == SCR_BAND ? NBANDS : NMODES;
  for (int i = 0; i < n; i++) {
    if (!inRect(x, y, gridCell(i, sheetCols(), sheetRows()))) continue;
    if (screen == SCR_BAND) setFreq(bandMem[i]);
    else if (modeAvailable(i)) setMode(MODES[i]);
    else return;
    showMain();
    return;
  }
}

// ----- direct frequency entry -----
const char* FE_KEYS[16] = {"7", "8", "9", "DEL",
                           "4", "5", "6", "CLR",
                           "1", "2", "3", "MHz",
                           ".", "0", "ESC", "kHz"};
String feText;
bool feError = false;

int feTop() { return L.portrait ? 64 : 48; }

Rect feKey(int i) {
  int kw = L.W / 4, kh = (L.H - feTop()) / 4;
  Rect r = {(int16_t)((i % 4) * kw), (int16_t)(feTop() + (i / 4) * kh), (int16_t)kw, (int16_t)kh};
  return r;
}

void drawFreqField() {
  int top = feTop();
  tft.fillRect(0, 0, L.W, top, C_BG);
  tft.setTextDatum(TL_DATUM);
  if (feError) { tft.setTextColor(C_RED, C_BG); tft.drawString("Out of range (0.1 - 60 MHz)", 4, 3, 1); }
  else { tft.setTextColor(C_DIM, C_BG); tft.drawString("Type a frequency, then MHz or kHz", 4, 3, 1); }
  tft.fillRoundRect(2, 13, L.W - 4, top - 16, 5, C_PANEL);
  tft.drawRoundRect(2, 13, L.W - 4, top - 16, 5, C_ACCENT);
  tft.setTextDatum(MR_DATUM);
  int cy = 13 + (top - 16) / 2;
  if (feText.length()) {
    tft.setTextColor(C_TEXT, C_PANEL);
    tft.drawString(feText, L.W - 12, cy, 4);
  } else {
    char b[24];
    snprintf(b, sizeof b, "%.3f kHz", rig.freq / 1000.0);
    tft.setTextColor(C_DIM, C_PANEL);
    tft.drawString(b, L.W - 12, cy, 4);
  }
}

void showFreqEntry() {
  screen = SCR_FREQ;
  feText = "";
  feError = false;
  tft.fillScreen(C_BG);
  drawFreqField();
  for (int i = 0; i < 16; i++) {
    Rect r = feKey(i);
    drawKbKey(r.x, r.y, r.w, r.h, FE_KEYS[i], (i % 4) == 3 || i == 14);
  }
}

void onFreqPress(int x, int y) {
  for (int i = 0; i < 16; i++) {
    if (!inRect(x, y, feKey(i))) continue;
    const char* k = FE_KEYS[i];
    feError = false;
    if (!strcmp(k, "DEL")) { if (feText.length()) feText.remove(feText.length() - 1); }
    else if (!strcmp(k, "CLR")) feText = "";
    else if (!strcmp(k, "ESC")) { showMain(); return; }
    else if (!strcmp(k, "MHz") || !strcmp(k, "kHz")) {
      double hz = atof(feText.c_str()) * (k[0] == 'M' ? 1e6 : 1e3);
      if (feText.length() && hz >= 100000 && hz <= 60000000) {
        setFreq((uint32_t)(hz + 0.5));
        showMain();
        return;
      }
      feError = true;
    } else if (feText.length() < 10) {
      if (!(k[0] == '.' && feText.indexOf(".") >= 0)) feText += k;
    }
    drawFreqField();
    return;
  }
}

// ----- touch calibration -----
// Four targets near the corners; a least-squares affine fit maps raw XPT2046
// readings to landscape coordinates, so swapped or mirrored axes are handled too.
int calStep = 0;                  // 0..3 = collecting, 4 = touch test
float calRx[4], calRy[4];
const int CAL_INSET = 24;

void calTarget(int i, int& x, int& y) {
  x = (i == 0 || i == 3) ? CAL_INSET : L.W - 1 - CAL_INSET;
  y = (i < 2) ? CAL_INSET : L.H - 1 - CAL_INSET;
}

void screenToLandscape(int x, int y, float& lx, float& ly) {
  switch (S.rot) {
    case 0:  lx = y;                ly = HAL_LH - 1 - x; break;
    case 2:  lx = HAL_LW - 1 - y;   ly = x;              break;
    case 3:  lx = HAL_LW - 1 - x;   ly = HAL_LH - 1 - y; break;
    default: lx = x;       ly = y;       break;
  }
}

bool solveAffine(const float* rx, const float* ry, const float* t, int n, float out[3]) {
  double sxx = 0, sxy = 0, sx = 0, syy = 0, sy = 0, sxt = 0, syt = 0, st = 0;
  for (int i = 0; i < n; i++) {
    sxx += (double)rx[i] * rx[i]; sxy += (double)rx[i] * ry[i]; sx += rx[i];
    syy += (double)ry[i] * ry[i]; sy += ry[i];
    sxt += (double)rx[i] * t[i];  syt += (double)ry[i] * t[i];  st += t[i];
  }
  double det = sxx * (syy * n - sy * sy) - sxy * (sxy * n - sy * sx) + sx * (sxy * sy - syy * sx);
  if (fabs(det) < 1e-6) return false;
  double da = sxt * (syy * n - sy * sy) - sxy * (syt * n - sy * st) + sx * (syt * sy - syy * st);
  double db = sxx * (syt * n - sy * st) - sxt * (sxy * n - sy * sx) + sx * (sxy * st - syt * sx);
  double dc = sxx * (syy * st - syt * sy) - sxy * (sxy * st - syt * sx) + sxt * (sxy * sy - syy * sx);
  out[0] = da / det; out[1] = db / det; out[2] = dc / det;
  return true;
}

void drawCalScreen() {
  tft.fillScreen(C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString("Touch calibration", L.W / 2, L.H / 2 - 26, 2);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("Press the center of each target", L.W / 2, L.H / 2 - 6, 1);
  tft.drawString("with a stylus until it moves", L.W / 2, L.H / 2 + 6, 1);
  char b[20];
  snprintf(b, sizeof b, "Point %d of 4", calStep + 1);
  tft.setTextColor(C_ACCENT, C_BG);
  tft.drawString(b, L.W / 2, L.H / 2 + 26, 2);
  int x, y;
  calTarget(calStep, x, y);
  tft.drawCircle(x, y, 10, C_ACCENT);
  tft.drawCircle(x, y, 3, C_ACCENT);
  tft.drawFastHLine(x - 16, y, 33, C_ACCENT);
  tft.drawFastVLine(x, y - 16, 33, C_ACCENT);
}

void startCalibration() {
  screen = SCR_CAL;
  calStep = 0;
  drawCalScreen();
}

void showTouchTest() {
  calStep = 4;
  tft.fillScreen(C_BG);
  drawTitleBar("Touch test", "Done", "Redo");
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("Draw on the screen: dots should", L.W / 2, L.H / 2 - 6, 1);
  tft.drawString("appear right under the stylus", L.W / 2, L.H / 2 + 6, 1);
  for (int i = 0; i < 4; i++) { int x, y; calTarget(i, x, y); tft.drawCircle(x, y, 6, C_EDGE); }
}

void finishCalibration() {
  float lx[4], ly[4], a[3], b[3];
  for (int i = 0; i < 4; i++) { int tx, ty; calTarget(i, tx, ty); screenToLandscape(tx, ty, lx[i], ly[i]); }
  bool ok = solveAffine(calRx, calRy, lx, 4, a) && solveAffine(calRx, calRy, ly, 4, b);
  float worst = 0;
  if (ok)
    for (int i = 0; i < 4; i++) {
      float ex = a[0] * calRx[i] + a[1] * calRy[i] + a[2] - lx[i];
      float ey = b[0] * calRx[i] + b[1] * calRy[i] + b[2] - ly[i];
      worst = max(worst, sqrtf(ex * ex + ey * ey));
    }
  if (!ok || worst > 20) {
    tft.fillScreen(C_BG);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_RED, C_BG);
    tft.drawString("Readings were inconsistent", L.W / 2, L.H / 2 - 8, 2);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString("Let's try again", L.W / 2, L.H / 2 + 12, 2);
    delay(1500);
    startCalibration();
    return;
  }
  for (int k = 0; k < 3; k++) { S.cal[k] = a[k]; S.cal[3 + k] = b[k]; }
  S.calValid = true;
  saveCal();
  Serial.printf("touch cal: %.5f %.5f %.2f | %.5f %.5f %.2f (fit error %.1f px)\n",
                S.cal[0], S.cal[1], S.cal[2], S.cal[3], S.cal[4], S.cal[5], worst);
  showTouchTest();
}

void onCalPress(int x, int y) {
  if (calStep >= 4) {                               // touch test
    if (y < TITLE_H) {
      if (x < 72) showSetup();
      else if (x > L.W - 72) startCalibration();
      return;
    }
    tft.fillCircle(x, y, 2, C_ACCENT);
    return;
  }
  // average raw readings for a moment while the stylus rests on the target
  long sx = 0, sy = 0;
  int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 350) {
    int rx, ry;
    if (halTouchRaw(rx, ry)) { sx += rx; sy += ry; n++; }
    delay(8);
  }
  if (n < 8) return;
  calRx[calStep] = (float)sx / n;
  calRy[calStep] = (float)sy / n;
  int tx, ty;
  calTarget(calStep, tx, ty);
  tft.fillCircle(tx, ty, 7, C_GREEN);
  delay(200);
  if (++calStep < 4) drawCalScreen();
  else finishCalibration();
}

void drawDecodesTitle() {
  int x0 = 70, w = L.W - 140;
  tft.fillRect(x0, 2, w, TITLE_H - 4, C_PANEL);
  const char* m = wsjtMode[0] ? wsjtMode : (ft8Count ? ft8ModeName(ft8[(ft8Head + FT8_MAX - 1) % FT8_MAX].mode) : "FT8");
  char t[32];
  if (wsjtDial) snprintf(t, sizeof t, "%s %.3f", m, wsjtDial / 1e6);
  else snprintf(t, sizeof t, "%s decodes", m);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(t, L.W / 2, 11, 2);
  String st = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() + ":" + WSJTX_UDP_PORT : String("no Wi-Fi");
  if (DEMO_MODE) st = "demo data";
  bool showStatus = decStatus[0] && millis() - decStatusAt < 5000;
  if (showStatus) st = decStatus;
  tft.setTextColor(showStatus ? C_AMBER : C_DIM, C_PANEL);
  tft.drawString(fitText(st, w, 1), L.W / 2, 26, 1);
}

const int DEC_FOOT_H = 30;
const char* DEC_MODES[3] = {"FT8", "FT4", "FT2"};

Rect decModeBtn(int i) {                          // three mode buttons, or four with a decode selected
  int n = decSel >= 0 ? 4 : 3, w = (L.W - 2 - 2 * n) / n;
  Rect r = {(int16_t)(2 + i * (w + 2)), (int16_t)(L.H - DEC_FOOT_H + 2), (int16_t)w, (int16_t)(DEC_FOOT_H - 4)};
  return r;
}

void drawDecodeFooter() {
  tft.fillRect(0, L.H - DEC_FOOT_H, L.W, DEC_FOOT_H, C_BG);
  tft.drawFastHLine(0, L.H - DEC_FOOT_H, L.W, C_EDGE);
  bool avail = DEMO_MODE || consoleOk;
  for (int i = 0; i < (decSel >= 0 ? 4 : 3); i++) {
    Rect r = decModeBtn(i);
    const char* lbl;
    uint16_t fill = C_PANEL, edge = C_EDGE, txt = C_TEXT;
    if (decSel >= 0) {                              // a decode is selected
      const char* SEL[4] = {"ANSWER", "LOG", "HALT", "CANCEL"};
      lbl = SEL[i];
      if (i == 0) { fill = C_GREEN; txt = C_BG; edge = C_GREEN; }
      if (i == 1) { edge = C_ACCENT; txt = C_ACCENT; }
      if (i == 2) { fill = C_TXBG; txt = C_RED; edge = C_RED; }
    } else {
      lbl = DEC_MODES[i];
      bool on = !strcmp(curMode(), DEC_MODES[i]);
      if (on) { fill = C_PASS; edge = C_ACCENT; txt = C_ACCENT; }
      if (!avail) txt = C_EDGE;
    }
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, edge);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(txt, fill);
    tft.drawString(lbl, r.x + r.w / 2, r.y + r.h / 2, 2);
  }
}

void setDecStatus(const char* t) {
  strncpy(decStatus, t, sizeof decStatus - 1);
  decStatus[sizeof decStatus - 1] = 0;
  decStatusAt = millis();
}


void drawDecodes() {
  const int rh = 12, top = TITLE_H + 3;
  int rows = (L.H - DEC_FOOT_H - top) / rh;
  drawDecodeFooter();
  tft.fillRect(0, TITLE_H, L.W, L.H - TITLE_H - DEC_FOOT_H, C_BG);
  drawDecodesTitle();
  if (!ft8Count) {
    int cy = TITLE_H + (L.H - TITLE_H - DEC_FOOT_H) / 2;
    const char* m = curMode();
    bool ftMode = !strcmp(m, "FT8") || !strcmp(m, "FT4") || !strcmp(m, "FT2");
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(ftMode ? C_TEXT : C_AMBER, C_BG);
    char t[48];
    if (ftMode) snprintf(t, sizeof t, "Decoding %s...", m);
    else snprintf(t, sizeof t, "The radio is in %s", m);
    tft.drawString(t, L.W / 2, cy - 22, 2);
    tft.setTextColor(C_DIM, C_BG);
    if (ftMode) tft.drawString("decodes appear after each period", L.W / 2, cy - 4, 1);
    else if (DEMO_MODE || consoleOk) tft.drawString("tap FT8, FT4 or FT2 below to start", L.W / 2, cy - 4, 1);
    else tft.drawString("jeSDR console (port 8081) not reachable", L.W / 2, cy - 4, 1);
    String me = (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("<this display>")) + ":" + WSJTX_UDP_PORT;
    if (feedRegistered) tft.drawString("decode feed registered in jeSDR", L.W / 2, cy + 12, 1);
    else {
      tft.drawString("jeSDR > More > Logging programs >", L.W / 2, cy + 12, 1);
      tft.drawString("WSJT-X UDP: add " + me, L.W / 2, cy + 24, 1);
    }
    return;
  }
  int maxc = (L.W - 6) / 6;
  char line[96];
  uint32_t prevSlot = 0xFFFFFFFF;
  tft.setTextDatum(TL_DATUM);
  for (int r = 0; r < rows && r < ft8Count; r++) {           // newest first
    int idx = (ft8Head - 1 - r + 2 * FT8_MAX) % FT8_MAX;
    const Ft8Decode& d = ft8[idx];
    int y = top + r * rh;
    unsigned long sec = d.ms / 1000;
    uint32_t slot = d.ms / (strcmp(d.mode, "+") ? 15000 : 7500);
    if (r && slot != prevSlot) tft.drawFastHLine(0, y - 1, L.W, C_GRID);   // new period
    prevSlot = slot;
    if (L.portrait)
      snprintf(line, sizeof line, "%02lu%02lu%02lu %3d %4u %s", sec / 3600, (sec / 60) % 60, sec % 60, d.snr, d.df, d.msg);
    else if (L.W < 400)                              // mode is in the title; keep room for distance
      snprintf(line, sizeof line, "%02lu%02lu%02lu %3d %4.1f %4u %s", sec / 3600, (sec / 60) % 60, sec % 60,
               d.snr, d.dt10 / 10.0, d.df, d.msg);
    else
      snprintf(line, sizeof line, "%02lu%02lu%02lu %3d %4.1f %4u %-3s %s", sec / 3600, (sec / 60) % 60, sec % 60,
               d.snr, d.dt10 / 10.0, d.df, ft8ModeName(d.mode), d.msg);
    // distance and bearing to the sender, right-aligned when there is room
    char db[20] = "";
    bool deg = false;
    int dist, brg;
    if (ft8DistBearing(d.msg, dist, brg)) {
      const char* u = S.miles ? "mi" : "km";
      snprintf(db, sizeof db, "%d%s %3d ", dist, u, brg);     // trailing space: room for the degree ring
      deg = true;
      if ((int)(strlen(line) + strlen(db)) + 1 > maxc) { snprintf(db, sizeof db, "%d%s", dist, u); deg = false; }
      if ((int)(strlen(line) + strlen(db)) + 1 > maxc) db[0] = 0;
    }
    if ((int)strlen(line) > maxc) line[maxc] = 0;
    bool cq = !strncmp(d.msg, "CQ ", 3) || !strcmp(d.msg, "CQ");
    uint16_t bg = idx == decSel ? C_PASS : C_BG;
    if (idx == decSel) tft.fillRect(0, y, L.W, rh, C_PASS);
    tft.setTextColor(d.lowConf ? C_DIM : (cq ? C_GREEN : C_TEXT), bg);
    tft.drawString(line, 3, y + 2, 1);
    {                                               // not worked yet: amber; not on this band: blue
      char wc[12], wg[5];
      ft8Sender(d.msg, wc, wg);
      uint16_t wcol = wc[0] && strcasecmp(wc, myCall) ? workedColor(wc) : 0;
      if (wcol) tft.fillRect(0, y + 1, 2, rh - 2, wcol);
    }
    if (db[0]) {
      tft.setTextDatum(TR_DATUM);
      tft.setTextColor(C_ACCENT, bg);
      tft.drawString(db, L.W - 3, y + 2, 1);
      if (deg) tft.drawCircle(L.W - 6, y + 3, 1, C_ACCENT);
      tft.setTextDatum(TL_DATUM);
    }
  }
}

void showDecodes() {
  screen = SCR_DECODES;
  decSel = -1;
  panelCtl = -1;
  ft8Unseen = false;
  tft.fillScreen(C_BG);
  drawTitleBar("", "Close", "Clear");
  drawDecodes();
  ft8Dirty = false;
}

void onDecodesPress(int x, int y) {
  if (y >= L.H - DEC_FOOT_H) {
    for (int i = 0; i < (decSel >= 0 ? 4 : 3); i++) {
      if (!inRect(x, y, decModeBtn(i))) continue;
      if (decSel >= 0 && i == 1) {                  // LOG: the form, filled in from this decode
        Ft8Decode d = ft8[decSel];
        decSel = -1;
        logFromDecode(d);
        return;
      }
      if (decSel >= 0) {
        const Ft8Decode& d = ft8[decSel];
        if (i == 0) {                               // ANSWER: jeSDR calls this station
          if (DEMO_MODE) setDecStatus("demo: would answer");
          else if (!wsjtFromPort) setDecStatus("no packets from jeSDR yet");
          else {
            char t[48];
            if (!txAllowed(t, sizeof t)) setDecStatus(t);
            else { sendWsjtReply(d); snprintf(t, sizeof t, "answering: %.36s", d.msg); setDecStatus(t); }
          }
        } else if (i == 2) {                        // HALT
          consoleQueue("ft8 halt");
          setDecStatus("halt sent");
        }
        decSel = -1;
      } else if (DEMO_MODE || consoleOk) {
        setMode(DEC_MODES[i]);
      }
      drawDecodes();
    }
    return;
  }
  if (y >= TITLE_H + 3) {                           // tap a decode to select it
    int r = (y - TITLE_H - 3) / 12;
    if (r < ft8Count) {
      int idx = (ft8Head - 1 - r + 2 * FT8_MAX) % FT8_MAX;
      decSel = (decSel == idx) ? -1 : idx;
      drawDecodes();
    }
    return;
  }
  if (y >= TITLE_H) return;
  if (x < 72) showMain();
  else if (x > L.W - 72) { ft8Clear(); drawDecodes(); ft8Dirty = false; }
}
