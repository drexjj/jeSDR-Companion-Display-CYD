// Network control (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Network control
// ============================================================================
bool ntpStarted = false;

void startNetwork() {
  if (DEMO_MODE) return;
  rc.stop();
  rig.online = false;
  strncpy(tciHost, S.host.c_str(), sizeof tciHost - 1);
  tciHost[sizeof tciHost - 1] = 0;
  tciEnabled = true;              // TCI carries RIT / XIT / notch even without the waterfall
  updateIqWanted();
  tciRestart = true;
  strncpy(conHost, S.host.c_str(), sizeof conHost - 1);
  conHost[sizeof conHost - 1] = 0;
  conRestart = true;
  // Wi-Fi on first, then drop an old connection: on the Tab5 the radio is a separate ESP32-C6,
  // and calls made before its link is up fail ("ESP-Hosted link not yet up")
  static bool evtHooked = false;                 // any Wi-Fi event proves the radio is answering
  if (!evtHooked) { evtHooked = true; WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) { wifiEvtAt = millis(); wifiEvtSeen = true; }); }
  wifiEvtAt = millis(); wifiKicks = 0;
  WiFi.mode(WIFI_STA);
  if (WiFi.isConnected()) { WiFi.disconnect(); delay(50); }
  WiFi.setAutoReconnect(true);
  if (wifiConfigured()) WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  ntpStarted = false;
  if (webStarted) { web.stop(); webStarted = false; }
  udp.stop();
  udpStarted = false;
  rigLastTry = 0;
  updateLed();
}

