// Screenshots, web server, backup and restore (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Setup / loop
// ============================================================================
// ============================================================================
// Screenshots
//
// Pixels are read back from the display controller (readRectRGB), so a
// screenshot shows exactly what is on the glass, in any rotation.
//
// USB: the PC sends "SCR\n" over the serial port. The reply is
//   "JSCR", width (u16 LE), height (u16 LE), format (u8, 1 = RLE565),
//   then per row: byte count (u16 LE) + runs of [count u8, RGB565 color u16 LE],
//   then "DONE". tools/jesdr_screen.py turns that into PNG files or a live window.
//
// Wi-Fi: http://<display-ip>/ shows the live screen with a "Save PNG" button;
//        http://<display-ip>/screen.bmp is the raw image.
// ============================================================================
static uint8_t shotRgb[HAL_MAXW * 3];
static uint8_t shotOut[HAL_MAXW * 3 + 2];


void pollSerialCmd() {
  static char buf[16];
  static int n = 0;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      buf[n] = 0;
      if (!strcmp(buf, "SCR")) sendScreenSerial();
      n = 0;
    } else if (n < (int)sizeof(buf) - 1) {
      buf[n++] = c;
    }
  }
}


// the page itself lives in shot_page.h (kept out of the .ino so the IDE's
// prototype scanner doesn't mistake its JavaScript for C++ functions)

// ----- web settings: everything on the SETUP screen -----
uint32_t webNetRestartAt = 0;      // deferred so the HTTP reply goes out first
uint32_t webResetAt = 0;
bool webRoutes = false;

bool webAuth() {
  if (!strlen(WEB_PASSWORD)) return true;
  if (web.authenticate("admin", WEB_PASSWORD)) return true;
  web.requestAuthentication();
  return false;
}

String jsonEsc(const String& v) {
  String o;
  for (unsigned i = 0; i < v.length(); i++) {
    char c = v.charAt(i);
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}


void handleGetSettings() {
  if (!webAuth()) return;
  String j = "{\"ssid\":\"";
  j += jsonEsc(S.ssid);
  j += "\",\"pass_set\":";
  j += S.pass.length() ? "true" : "false";
  j += ",\"host\":\"";
  j += jsonEsc(S.host);
  j += "\",\"radio\":" + String(S.radio) + ",\"hpsdrok\":" + String(HPSDR_OK) + ",\"smcal\":" + String(S.smCal);
  j += ",\"rot\":";
  j += String(S.rot);
  j += ",\"invert\":";
  j += S.invert ? "true" : "false";
  j += ",\"swaprb\":";
  j += S.swapRB ? "true" : "false";
  j += ",\"panelopts\":";
  j += HAL_PANEL_OPTS ? "true" : "false";
  j += ",\"cal\":";
  j += S.calValid ? "true" : "false";
  j += ",\"wf\":";
  j += S.wf ? "true" : "false";
  j += ",\"span\":";
  j += String(SPANS[S.spanIdx]);
  j += ",\"iqinv\":";
  j += S.inv ? "true" : "false";
  j += ",\"peak\":" + String(S.peakIdx);
  j += ",\"wfblk\":" + String(S.wfBlk);
  j += ",\"wfcon\":" + String(S.wfCon);
  j += ",\"bplan\":" + String(S.bandPlan);
  j += ",\"miles\":";
  j += S.miles ? "true" : "false";
  j += ",\"pota\":";
  j += S.pota ? "true" : "false";
  j += ",\"cluster\":" + String(S.cluster);
  j += ",\"chost\":\"" + jsonEsc(S.clusterHost) + "\"";
  j += ",\"spotstatus\":\"" + jsonEsc(String(spotStatus)) + "\"";
  j += ",\"swrmax\":" + String(S.swrMax);
  j += ",\"bguard\":";
  j += S.bandGuard ? "true" : "false";
  j += ",\"bright\":" + String(S.bright) + ",\"dim\":" + String(S.dim);
  j += ",\"night\":";
  j += S.night ? "true" : "false";
  j += ",\"solar\":";
  j += S.solar ? "true" : "false";
  j += ",\"knob\":";
  j += S.knob ? "true" : "false";
  j += ",\"kna\":" + String(S.knA) + ",\"knb\":" + String(S.knB) + ",\"kns\":" + String(S.knSw);
  j += ",\"supply\":";
  if (supplyOk) { char sb[48]; snprintf(sb, sizeof sb, "{\"v\":%.2f,\"a\":%.2f}", (float)supplyV, (float)supplyA); j += sb; }
  else j += "null";
  j += ",\"hasaudio\":";
#if defined(HAL_AUDIO_TAB5)
  j += "true";
#else
  j += "false";
#endif
  j += ",\"audio\":";
  j += S.audio ? "true" : "false";
  j += ",\"vol\":" + String(S.vol) + ",\"vold\":" + String(S.volDig) + ",\"wpassset\":";
  j += S.webPass.length() ? "true" : "false";
  j += ",\"audiost\":\"" + jsonEsc(String(webAudioStatus())) + "\"";
  j += ",\"kndiv\":" + String(S.knDiv) + ",\"knrev\":";
  j += S.knRev ? "true" : "false";
  j += ",\"knmsg\":\"" + jsonEsc(String(knobMsg)) + "\"";
  j += ",\"ota\":{\"supported\":";
  j += otaSupported() ? "true" : "false";
  j += ",\"state\":" + String(otaState) + ",\"remote\":\"" + jsonEsc(String(otaRemote)) + "\",\"msg\":\"" +
       jsonEsc(String(otaMsg)) + "\"}";
  j += ",\"ftm\":[";
  for (int i = 0; i < 4; i++) {
    if (i) j += ",";
    j += "\"";
    j += jsonEsc(S.ftm[i]);
    j += "\"";
  }
  j += "]";
  j += ",\"ip\":\"";
  j += WiFi.localIP().toString();
  j += "\",\"version\":\"";
  j += FW_VERSION;
  j += "\",\"board\":\"";
  j += BOARD_NAME;
  j += "\"}";
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", j);
}

uint32_t radioRestartAt = 0;                       // SETUP's "Radio" changed: restart into it

void handlePostSettings() {
  if (!webAuth()) return;
  bool net = false, rot = false;
  if (web.hasArg("ssid")) {
    String v = web.arg("ssid");
    v.trim();
    if (v.length() && v != S.ssid) { S.ssid = v; net = true; }
  }
  if (web.arg("open") == "1") {
    if (S.pass.length()) { S.pass = ""; net = true; }
  } else if (web.hasArg("pass") && web.arg("pass").length() && web.arg("pass") != S.pass) {
    S.pass = web.arg("pass");
    net = true;
  }
  if (web.hasArg("host")) {
    String v = web.arg("host");
    v.trim();
    if (v.length() && v != S.host) { S.host = v; net = true; }
    if (!v.length() && web.arg("radio") == "1" && S.host.length()) { S.host = ""; }   // HPSDR: empty = find it
  }
  if (web.hasArg("smcal")) S.smCal = constrain(web.arg("smcal").toInt(), -40, 40);   // HPSDR S-meter offset
  if (web.hasArg("radio")) {                      // what the display talks to: takes a restart
    int r = constrain(web.arg("radio").toInt(), 0, HPSDR_OK ? 1 : 0);
    if (r != S.radio) { S.radio = r; radioRestartAt = millis() + 1500; }
  }
  if (web.hasArg("rot")) {
    int r = web.arg("rot").toInt();
    if (r >= 0 && r <= 3 && r != S.rot) { S.rot = r; rot = true; }
  }
  if (web.hasArg("invert")) {
    bool v = web.arg("invert") == "1";
    if (v != S.invert) { S.invert = v; halSetPanelOpts(S.invert, S.swapRB); }
  }
  if (web.hasArg("swaprb")) {
    bool v = web.arg("swaprb") == "1";
    if (v != S.swapRB) { S.swapRB = v; halSetPanelOpts(S.invert, S.swapRB); }
  }
  if (web.hasArg("wf")) {
    bool v = web.arg("wf") == "1";
    if (v != S.wf) { S.wf = v; updateIqWanted(); dScope = true; }
  }
  if (web.hasArg("span")) {
    long v = web.arg("span").toInt();
    for (int k = 0; k < NSPANS; k++) if ((long)SPANS[k] == v && k != S.spanIdx && spanOk(k)) { S.spanIdx = k; uiWaterfallReset(); }
  }
  if (web.hasArg("iqinv")) S.inv = web.arg("iqinv") == "1";
  if (web.hasArg("peak"))  S.peakIdx  = constrain((int)web.arg("peak").toInt(), 0, 4);
  if (web.hasArg("wfblk")) S.wfBlk    = constrain((int)web.arg("wfblk").toInt(), 0, 5);
  if (web.hasArg("wfcon")) S.wfCon    = constrain((int)web.arg("wfcon").toInt(), 0, 3);
  if (web.hasArg("bplan")) S.bandPlan = constrain((int)web.arg("bplan").toInt(), 0, 4);
  if (web.hasArg("miles")) S.miles    = web.arg("miles") == "1";
  if (web.hasArg("swrmax")) S.swrMax  = constrain((int)web.arg("swrmax").toInt(), 0, 3);
  if (web.hasArg("bguard")) S.bandGuard = web.arg("bguard") == "1";
  if (web.hasArg("bright")) { S.bright = constrain((int)web.arg("bright").toInt(), 0, 3); halSetBrightness(brightLevel()); }
  if (web.hasArg("dim"))    { S.dim = constrain((int)web.arg("dim").toInt(), 0, 5); wakeScreen(); }
  if (web.hasArg("night"))  { bool n = web.arg("night") == "1"; if (n != S.night) { S.night = n; themeDirty = true; } }
  if (web.hasArg("knob") || web.hasArg("kna")) {
    if (web.hasArg("knob"))  S.knob  = web.arg("knob") == "1";
    if (web.hasArg("kna"))   S.knA   = constrain((int)web.arg("kna").toInt(), -1, 63);
    if (web.hasArg("knb"))   S.knB   = constrain((int)web.arg("knb").toInt(), -1, 63);
    if (web.hasArg("kns"))   S.knSw  = constrain((int)web.arg("kns").toInt(), -1, 63);
    if (web.hasArg("kndiv")) S.knDiv = constrain((int)web.arg("kndiv").toInt(), 0, 2);
    if (web.hasArg("knrev")) S.knRev = web.arg("knrev") == "1";
    knobBegin();
  }
  if (web.hasArg("audio")) {
    bool a = web.arg("audio") == "1";
    if (web.hasArg("vol"))  S.vol = constrain((int)web.arg("vol").toInt() / 5 * 5, 0, 100);
    if (web.hasArg("vold")) S.volDig = constrain((int)web.arg("vold").toInt() / 5 * 5, 0, 100);
    spkApply();
    if (web.hasArg("wpass") && web.arg("wpass").length()) S.webPass = web.arg("wpass");
#if defined(HAL_AUDIO_TAB5)
    if (a != S.audio) { S.audio = a; if (a) webAudioBegin(); themeDirty = true; relayoutDirty = true; }
#endif
  }
  if (web.hasArg("solar"))  { bool o = web.arg("solar") == "1"; if (o && !S.solar) solarWant = true; S.solar = o; dSub = true; }
  if (web.hasArg("pota") || web.hasArg("cluster") || web.hasArg("chost")) {
    bool p = web.hasArg("pota") ? web.arg("pota") == "1" : S.pota;
    int c = web.hasArg("cluster") ? constrain((int)web.arg("cluster").toInt(), 0, 4) : S.cluster;
    String h = web.hasArg("chost") ? web.arg("chost") : S.clusterHost;
    h.trim();
    if (p != S.pota || c != S.cluster || h != S.clusterHost) { S.pota = p; S.cluster = c; S.clusterHost = h; spotRestart = true; }
  }
  for (int i = 0; i < 4; i++) {
    char k[6];
    snprintf(k, sizeof k, "ftm%d", i + 1);
    if (web.hasArg(k)) { String v = web.arg(k); v.trim(); S.ftm[i] = v; }
  }
  if (screen == SCR_MACROS) macroDirty = true;
  saveSettings();
  if (rot) { applyRotation(); redrawCurrentScreen(); }
  else if (screen == SCR_SETUP) showSetup();
  String j = "{\"ok\":true,\"reconnect\":";
  j += net ? "true" : "false";
  j += "}";
  web.send(200, "application/json", j);
  if (net) webNetRestartAt = millis() + 800;
}

void handleScan() {
  if (!webAuth()) return;
  int n = WiFi.scanNetworks();
  String j = "[";
  int shown = 0;
  for (int i = 0; i < n && shown < 20; i++) {
    String ss = WiFi.SSID(i);
    if (!ss.length()) continue;
    if (shown++) j += ",";
    j += "{\"ssid\":\"";
    j += jsonEsc(ss);
    j += "\",\"rssi\":";
    j += String(WiFi.RSSI(i));
    j += ",\"open\":";
    j += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false";
    j += "}";
  }
  j += "]";
  WiFi.scanDelete();
  web.send(200, "application/json", j);
}

void handleCalibrate() {
  if (!webAuth()) return;
  startCalibration();
  web.send(200, "application/json", "{\"ok\":true}");
}

// ---- Settings backup and restore ------------------------------------------------------------
// A text file with every key in the "jesdr" settings namespace, one per line:
//   jeSDR companion settings 1 <board env>
//   <type> <key> <value>       type: u8 i8 u16 i16 u32 i32 str blob; str is %-escaped, blob is hex
// Reading the namespace (not a fixed list) means new settings are backed up without changes here.
const char BACKUP_MAGIC[] = "jeSDR companion settings 1";

String pctEsc(const char* v) {
  String o;
  for (const char* p = v; *p; p++) {
    uint8_t c = *p;
    if (c < 0x21 || c == '%' || c > 0x7E) { char b[4]; snprintf(b, sizeof b, "%%%02X", c); o += b; }
    else o += (char)c;
  }
  return o;
}

void handleBackup() {
  if (!webAuth()) return;
  nvs_handle_t h;
  if (nvs_open("jesdr", NVS_READONLY, &h) != ESP_OK) { web.send(500, "text/plain", "No settings saved yet"); return; }
  web.sendHeader("Content-Disposition", String("attachment; filename=\"jesdr-companion-") + PIOENV + "-settings.txt\"");
  web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  web.send(200, "text/plain", "");
  web.sendContent(String(BACKUP_MAGIC) + " " + (PIOENV[0] ? PIOENV : BOARD_NAME) + "\n");
  nvs_iterator_t it = nullptr;
  esp_err_t res = nvs_entry_find(NVS_DEFAULT_PART_NAME, "jesdr", NVS_TYPE_ANY, &it);
  while (res == ESP_OK) {
    nvs_entry_info_t e;
    nvs_entry_info(it, &e);
    String line;
    char b[24];
    switch (e.type) {
      case NVS_TYPE_U8:  { uint8_t v;  nvs_get_u8(h, e.key, &v);  snprintf(b, sizeof b, "u8 %s %u", e.key, v); line = b; break; }
      case NVS_TYPE_I8:  { int8_t v;   nvs_get_i8(h, e.key, &v);  snprintf(b, sizeof b, "i8 %s %d", e.key, v); line = b; break; }
      case NVS_TYPE_U16: { uint16_t v; nvs_get_u16(h, e.key, &v); line = String("u16 ") + e.key + " " + v; break; }
      case NVS_TYPE_I16: { int16_t v;  nvs_get_i16(h, e.key, &v); line = String("i16 ") + e.key + " " + v; break; }
      case NVS_TYPE_U32: { uint32_t v; nvs_get_u32(h, e.key, &v); line = String("u32 ") + e.key + " " + v; break; }
      case NVS_TYPE_I32: { int32_t v;  nvs_get_i32(h, e.key, &v); line = String("i32 ") + e.key + " " + v; break; }
      case NVS_TYPE_STR: {
        size_t n = 0;
        if (nvs_get_str(h, e.key, nullptr, &n) == ESP_OK && n < 1024) {
          char* v = (char*)malloc(n);
          if (v && nvs_get_str(h, e.key, v, &n) == ESP_OK) line = String("str ") + e.key + " " + pctEsc(v);
          free(v);
        }
        break;
      }
      case NVS_TYPE_BLOB: {
        size_t n = 0;
        if (nvs_get_blob(h, e.key, nullptr, &n) == ESP_OK && n <= 2048) {
          uint8_t* v = (uint8_t*)malloc(n ? n : 1);
          if (v && nvs_get_blob(h, e.key, v, &n) == ESP_OK) {
            line = String("blob ") + e.key + " ";
            line.reserve(line.length() + 2 * n);
            for (size_t i = 0; i < n; i++) { char x[3]; snprintf(x, sizeof x, "%02x", v[i]); line += x; }
          }
          free(v);
        }
        break;
      }
      default: break;
    }
    if (line.length()) web.sendContent(line + "\n");
    res = nvs_entry_next(&it);
  }
  nvs_release_iterator(it);
  nvs_close(h);
  web.sendContent("");
}

// Restore: check the whole file first, then replace every setting with the file's and restart.
// From a different board the touch calibration and the knob pins are left out.
void handleRestore() {
  if (!webAuth()) return;
  String body = web.arg("plain");
  int nl = body.indexOf('\n');
  String head = body.substring(0, nl < 0 ? body.length() : nl);
  head.trim();
  if (!head.startsWith(BACKUP_MAGIC)) { web.send(400, "text/plain", "That isn't a jeSDR companion settings file"); return; }
  String from = head.substring(strlen(BACKUP_MAGIC));
  from.trim();
  String here = PIOENV[0] ? PIOENV : BOARD_NAME;
  bool sameBoard = from == here;
  // pass 1 checks, pass 2 writes
  for (int pass = 0; pass < 2; pass++) {
    nvs_handle_t h = 0;
    if (pass == 1) {
      if (nvs_open("jesdr", NVS_READWRITE, &h) != ESP_OK) { web.send(500, "text/plain", "Can't open the settings"); return; }
      nvs_erase_all(h);
    }
    int pos = nl < 0 ? body.length() : nl + 1, lineNo = 1, count = 0;
    while (pos < (int)body.length()) {
      int e = body.indexOf('\n', pos);
      if (e < 0) e = body.length();
      String line = body.substring(pos, e);
      pos = e + 1;
      lineNo++;
      line.trim();
      if (!line.length()) continue;
      int s1 = line.indexOf(' '), s2 = s1 < 0 ? -1 : line.indexOf(' ', s1 + 1);
      String type = s1 < 0 ? line : line.substring(0, s1);
      String key = s1 < 0 ? String() : (s2 < 0 ? line.substring(s1 + 1) : line.substring(s1 + 1, s2));
      String val = s2 < 0 ? String() : line.substring(s2 + 1);
      bool ok = key.length() > 0 && key.length() < NVS_KEY_NAME_MAX_SIZE;
      if (ok && !sameBoard && (key == "cal" || key == "knA" || key == "knB" || key == "knS")) continue;
      long n = val.toInt();
      if (ok && type == "blob" && (val.length() % 2 || val.length() > 4096)) ok = false;
      if (ok && type != "u8" && type != "i8" && type != "u16" && type != "i16" && type != "u32" && type != "i32" &&
          type != "str" && type != "blob") ok = false;
      if (!ok) {
        if (h) nvs_close(h);
        web.send(400, "text/plain", "Line " + String(lineNo) + " isn't a setting: nothing was changed");
        return;
      }
      if (pass == 0) continue;
      const char* k = key.c_str();
      if (type == "u8") nvs_set_u8(h, k, (uint8_t)n);
      else if (type == "i8") nvs_set_i8(h, k, (int8_t)n);
      else if (type == "u16") nvs_set_u16(h, k, (uint16_t)n);
      else if (type == "i16") nvs_set_i16(h, k, (int16_t)n);
      else if (type == "u32") nvs_set_u32(h, k, (uint32_t)strtoul(val.c_str(), nullptr, 10));
      else if (type == "i32") nvs_set_i32(h, k, (int32_t)n);
      else if (type == "str") {
        String v;
        for (int i = 0; i < (int)val.length(); i++) {
          if (val[i] == '%' && i + 2 < (int)val.length()) { v += (char)strtol(val.substring(i + 1, i + 3).c_str(), nullptr, 16); i += 2; }
          else v += val[i];
        }
        nvs_set_str(h, k, v.c_str());
      } else {
        size_t len = val.length() / 2;
        uint8_t* b = (uint8_t*)malloc(len ? len : 1);
        if (b) {
          for (size_t i = 0; i < len; i++) b[i] = (uint8_t)strtol(val.substring(2 * i, 2 * i + 2).c_str(), nullptr, 16);
          nvs_set_blob(h, k, b, len);
          free(b);
        }
      }
      count++;
    }
    if (pass == 1) {
      nvs_commit(h);
      nvs_close(h);
      web.send(200, "text/plain", String("Restored ") + count + " settings" +
               (sameBoard ? "" : " (from a " + from + ": touch calibration and knob pins kept out)") + ". Restarting...");
      delay(800);
      ESP.restart();
    }
  }
}

void resetAllSettings() {
  prefs.begin("jesdr", false);
  prefs.clear();
  prefs.end();
  ESP.restart();
}

void handleOta() {
  String a = web.arg("action");
  if (!otaSupported()) { web.send(400, "text/plain", "This build updates over USB only"); return; }
  if (a == "check") { otaCheckReq = true; web.send(200, "text/plain", "checking"); return; }
  if (a == "install") {
    if (otaState != OTA_AVAIL) { web.send(409, "text/plain", "No update available; check first"); return; }
    otaInstallReq = true;
    web.send(200, "text/plain", "installing");
    return;
  }
  web.send(400, "text/plain", "action must be check or install");
}

void handleReset() {
  if (!webAuth()) return;
  if (web.arg("confirm") != "yes") { web.send(400, "application/json", "{\"ok\":false}"); return; }
  web.send(200, "application/json", "{\"ok\":true}");
  webResetAt = millis() + 500;
}

void handleShotPage() {
  if (!webAuth()) return;
  web.send_P(200, "text/html", SHOT_PAGE);
}


void pollWeb() {
  if (!SCREEN_WEB || DEMO_MODE) return;
  if (webResetAt && (int32_t)(millis() - webResetAt) >= 0) resetAllSettings();
  if (webNetRestartAt && (int32_t)(millis() - webNetRestartAt) >= 0) { webNetRestartAt = 0; startNetwork(); }
  if (WiFi.status() != WL_CONNECTED) return;
  if (!webRoutes) {
    web.on("/", handleShotPage);
    web.on("/screen.bmp", handleShotBmp);
    web.on("/api/settings", HTTP_GET, handleGetSettings);
    web.on("/api/settings", HTTP_POST, handlePostSettings);
    web.on("/api/scan", handleScan);
    web.on("/api/calibrate", HTTP_POST, handleCalibrate);
    web.on("/api/ota", HTTP_POST, handleOta);
    web.on("/api/reset", HTTP_POST, handleReset);
    web.on("/api/backup", HTTP_GET, handleBackup);
    web.on("/api/restore", HTTP_POST, handleRestore);
    webRoutes = true;
  }
  if (!webStarted) { web.begin(); webStarted = true; }
  web.handleClient();
}
