// Over-the-air updates (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Over-the-air updates from the GitHub Pages site (OTA_BASE in config.h)
// ============================================================================
volatile int otaState = OTA_IDLE;
char otaRemote[32] = "";
char otaMsg[48] = "";
uint32_t otaArmedAt = 0;
uint32_t wifiUpAt = 0;

bool otaSupported() { return PIOENV[0] && esp_ota_get_next_update_partition(nullptr) != nullptr; }

void otaSetState(int st, const char* msg) {
  otaState = st;
  if (msg) { strncpy(otaMsg, msg, sizeof otaMsg - 1); otaMsg[sizeof otaMsg - 1] = 0; }
  otaDirty = true;
}

// runs on core 0 (spot task): asked for, or once about a minute after Wi-Fi comes up
bool otaLowMem() { return lowMem(); }

void otaPollCheck() {
  static bool autoDone = false;
  if (!wifiUpAt) wifiUpAt = millis();
  if (otaLowMem()) return;                      // checked from loop() instead: see otaCheckLowMem()
  bool autoNow = !autoDone && millis() - wifiUpAt > 60000;
  if (!otaCheckReq && !autoNow) return;
  autoDone = true;
  otaCheckReq = false;
  if (!otaSupported() || otaState == OTA_RUNNING) return;
  otaSetState(OTA_CHECKING, "checking...");
  if (!tlsBegin("update check")) { otaSetState(OTA_FAIL, "not enough free memory, try again"); return; }
  otaFetchVersion();
  tlsEnd();
}

// Boards without PSRAM: HTTPS only fits with the screen buffers and the IQ stream out of the
// way, and freeing the 52 KB waterfall buffer while running risks never getting it back in one
// piece. So these boards restart into a short update mode that has only Wi-Fi running, check
// (or install), and restart normally with the result. RTC memory carries it across restarts.
RTC_NOINIT_ATTR uint32_t maintMagic;
RTC_NOINIT_ATTR uint32_t maintArg;
RTC_NOINIT_ATTR char maintRemote[32];
RTC_NOINIT_ATTR char maintMsg[48];
const uint32_t MAINT_CHECK = 0x4A534331, MAINT_INSTALL = 0x4A534932, MAINT_RESULT = 0x4A535233;
bool otaAutoTried = false;
bool maintShowSetup = false;

void maintRestart(uint32_t what, const char* line) {
  strncpy(maintRemote, otaRemote, sizeof maintRemote - 1);
  maintRemote[sizeof maintRemote - 1] = 0;
  maintMagic = what;
  splash(line);
  delay(600);
  ESP.restart();
}

void otaCheckLowMem() {
  otaCheckReq = false;
  otaAutoTried = true;
  if (!otaSupported() || otaState == OTA_RUNNING || WiFi.status() != WL_CONNECTED) return;
  maintRestart(MAINT_CHECK, "Restarting to check for updates");
}

// called from setup() before anything else is started; never returns
void runMaintenance(uint32_t what) {
  bool install = what == MAINT_INSTALL;
  maintMagic = 0;
  memReport("update mode");
  splash(install ? "Firmware update: connecting to Wi-Fi" : "Checking for updates: connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
  if (WiFi.status() != WL_CONNECTED) otaSetState(OTA_FAIL, "no Wi-Fi for the update check");
  else if (!install) {
    splash("Checking for updates...");
    otaFetchVersion();
  } else {
    strncpy(otaRemote, maintRemote, sizeof otaRemote - 1);
    otaRemote[sizeof otaRemote - 1] = 0;
    otaState = OTA_AVAIL;
    otaInstall();                               // restarts by itself when the update succeeds
  }
  maintArg = otaState == OTA_RUNNING ? OTA_FAIL : otaState;
  strncpy(maintRemote, otaRemote, sizeof maintRemote - 1);
  maintRemote[sizeof maintRemote - 1] = 0;
  strncpy(maintMsg, otaMsg, sizeof maintMsg - 1);
  maintMsg[sizeof maintMsg - 1] = 0;
  maintMagic = MAINT_RESULT;
  splash(otaState == OTA_AVAIL ? "Update available, restarting" : "Done, restarting");
  delay(800);
  ESP.restart();
}

// called early in setup(): pick up a result from the update mode
void maintTakeResult() {
  if (maintMagic != MAINT_RESULT) return;
  maintMagic = 0;
  otaState = maintArg <= OTA_FAIL ? (int)maintArg : OTA_FAIL;
  maintRemote[sizeof maintRemote - 1] = 0;
  maintMsg[sizeof maintMsg - 1] = 0;
  strcpy(otaRemote, maintRemote);
  strcpy(otaMsg, maintMsg);
  otaAutoTried = true;
  maintShowSetup = true;
}

void otaFetchVersion() {
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(c, OTA_BASE "version.json")) { otaSetState(OTA_FAIL, "can't reach the update site"); return; }
  int code = http.GET();
  if (code != 200) {
    http.end();
    char t[48];
    snprintf(t, sizeof t, "update site answered %d", code);
    otaSetState(OTA_FAIL, t);
    return;
  }
  String body = http.getString();
  http.end();
  int v = body.indexOf("\"version\"");
  int q1 = v >= 0 ? body.indexOf('"', body.indexOf(':', v) + 1) : -1;
  int q2 = q1 >= 0 ? body.indexOf('"', q1 + 1) : -1;
  if (q2 < 0) { otaSetState(OTA_FAIL, "no version on the update site"); return; }
  String remote = body.substring(q1 + 1, q2);
  if (body.indexOf(String("\"env\": \"") + PIOENV + "\"") < 0) {
    otaSetState(OTA_FAIL, "this board isn't on the update site");
    return;
  }
  strncpy(otaRemote, remote.c_str(), sizeof otaRemote - 1);
  otaRemote[sizeof otaRemote - 1] = 0;
  if (remote == FW_VERSION) otaSetState(OTA_CURRENT, "up to date");
  else otaSetState(OTA_AVAIL, "update available");
}



String otaRowText() {
  String v = String("v") + FW_VERSION;
  if (!otaSupported()) return v + " (USB updates)";
  switch (otaState) {
    case OTA_CHECKING: return v + "  checking...";
    case OTA_CURRENT:  return v + "  up to date";
    case OTA_AVAIL:
      if (otaArmedAt && millis() - otaArmedAt < 5000) return "tap again: install v" + String(otaRemote);
      return "update to v" + String(otaRemote);
    case OTA_FAIL:     return String(otaMsg);
    case OTA_RUNNING:  return "installing...";
  }
  return v + (otaLowMem() ? "  tap to check (restarts)" : "  tap to check");
}
