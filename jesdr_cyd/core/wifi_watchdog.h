// Wi-Fi silent-connect watchdog (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Wi-Fi silent-connect watchdog (from qmx-panadapter). Now and then the Wi-Fi radio accepts
// a connect and then says nothing at all: no "connected", no "disconnected", so the normal
// retries never start and the display stays offline until a restart. After 60 s of silence
// while not connected the connect is issued again, up to 3 times; then the status line asks
// for a restart. Any Wi-Fi event ends the spell.
// ============================================================================
#if defined(BOARD_TAB5) && defined(ESP_PLATFORM)
// ============================================================================
// The Tab5's Wi-Fi is a separate ESP32-C6 on an SDIO link. Now and then that link stops carrying
// traffic while the C6 still reports "connected": DNS fails (-54), connections abort (errno 113),
// and no Wi-Fi event ever comes, so nothing above notices. Every 20 s the router (the gateway) is
// pinged; when three rounds in a row get no answer, Wi-Fi is connected again; if a minute after that
// it still gets no answer, the Tab5 restarts, which also resets the C6 (its reset pin is pulsed at
// every boot). Only once the router has answered since boot: one that ignores pings changes nothing.
// ============================================================================
#include "ping/ping_sock.h"
volatile int pingOkCount = 0;
volatile bool pingFinished = false;
esp_ping_handle_t pingH = nullptr;
bool pingEverOk = false;

void pingCb(esp_ping_handle_t, void*) { pingOkCount++; }
void pingEndCb(esp_ping_handle_t, void*) { pingFinished = true; }
bool pingGateway() {
  IPAddress gw = WiFi.gatewayIP();
  if (gw == IPAddress(0, 0, 0, 0)) return false;
  esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
  cfg.target_addr.type = IPADDR_TYPE_V4;
  cfg.target_addr.u_addr.ip4.addr = (uint32_t)gw;
  cfg.count = 3;
  cfg.interval_ms = 300;
  cfg.timeout_ms = 1500;
  cfg.task_stack_size = 3072;
  esp_ping_callbacks_t cb = {};
  cb.on_ping_success = pingCb;
  cb.on_ping_end = pingEndCb;
  pingOkCount = 0;
  pingFinished = false;
  if (esp_ping_new_session(&cfg, &cb, &pingH) != ESP_OK) { pingH = nullptr; return false; }
  esp_ping_start(pingH);
  return true;
}

void wifiTrafficWatchdog() {
  static uint32_t lastPing = 0;
  static int fails = 0, stage = 0;               // stage 1: Wi-Fi connected again once already
  if (WiFi.status() != WL_CONNECTED) return;     // not connected: wifiWatchdog() handles that
  if (pingH && pingFinished) {                   // a round of pings ended
    bool ok = pingOkCount > 0;
    esp_ping_stop(pingH);
    esp_ping_delete_session(pingH);
    pingH = nullptr;
    if (ok) {
      if (fails || stage) Serial.println("[wifi] the router answers again");
      pingEverOk = true;
      fails = 0; stage = 0;
    } else if (pingEverOk) {
      fails++;
      Serial.printf("[wifi] Wi-Fi says connected, but the router doesn't answer (%d of 3)\n", fails);
    }
  }
  if (!pingH && millis() - lastPing > 20000) { lastPing = millis(); pingGateway(); }
  if (fails < 3) return;
  fails = 0;
  if (stage == 0) {
    stage = 1;
    Serial.println("[wifi] no traffic on the Wi-Fi link: connecting again");
    WiFi.disconnect();
    WiFi.begin(S.ssid.c_str(), S.pass.c_str());
    wifiEvtAt = millis();
    wifiEvtSeen = false;
  } else {
    Serial.println("[wifi] still no traffic after connecting again: restarting (this resets the Wi-Fi chip)");
    Serial.flush();
    delay(200);
    ESP.restart();
  }
}
#endif

void wifiWatchdog() {
  if (DEMO_MODE || !wifiConfigured()) return;
#if defined(BOARD_TAB5) && defined(ESP_PLATFORM)
  wifiTrafficWatchdog();
#endif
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
