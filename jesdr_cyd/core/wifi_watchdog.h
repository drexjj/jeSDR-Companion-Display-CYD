// Wi-Fi silent-connect watchdog (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Wi-Fi silent-connect watchdog (from qmx-panadapter). Now and then the Wi-Fi radio accepts
// a connect and then says nothing at all: no "connected", no "disconnected", so the normal
// retries never start and the display stays offline until a restart. After 60 s of silence
// while not connected the connect is issued again, up to 3 times; then the status line asks
// for a restart. Any Wi-Fi event ends the spell.
// ============================================================================
void wifiWatchdog() {
  if (DEMO_MODE || !wifiConfigured()) return;
  if (wifiEvtSeen) {
    wifiEvtSeen = false;
    if (wifiKicks) Serial.printf("[wifi] the radio answered after %d repeated connect(s)\n", wifiKicks);
    if (wifiStuck) { wifiStuck = false; if (screen == SCR_MAIN) dSub = true; }
    wifiKicks = 0;
  }
  if (WiFi.status() == WL_CONNECTED || millis() - wifiEvtAt < 60000) return;
  if (wifiKicks < 3) {
    wifiKicks++;
    Serial.printf("[wifi] no Wi-Fi event for %lu s while not connected; connecting again (%d of 3)\n",
                  (unsigned long)((millis() - wifiEvtAt) / 1000), wifiKicks);
    WiFi.disconnect();
    WiFi.begin(S.ssid.c_str(), S.pass.c_str());
    wifiEvtAt = millis();
    wifiEvtSeen = false;                         // the disconnect's own event is not an answer
  } else if (!wifiStuck) {
    wifiStuck = true;
    Serial.println("[wifi] the Wi-Fi radio is not answering; a restart is needed");
    if (screen == SCR_MAIN) dSub = true;
  }
}
