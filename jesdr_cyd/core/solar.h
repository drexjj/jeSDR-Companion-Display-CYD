// Solar and band conditions (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Solar and band conditions from hamqsl.com (N0NBH), every 30 minutes
// ============================================================================
SolarData solar = {};
portMUX_TYPE solarMux = portMUX_INITIALIZER_UNLOCKED;
volatile bool solarWant = false, solarDirty = false;
int sfiNow() { return S.solar && solar.ok ? solar.sfi : -1; }   // the solar flux, -1 not known
char solarStatus[72] = "";
const char* const SOLAR_BANDS[4] = {"80m-40m", "30m-20m", "17m-15m", "12m-10m"};

void demoSolar() {
  SolarData d = {};
  d.ok = true; d.sfi = 162; d.ssn = 118; d.a = 9; d.k = 2;
  strcpy(d.xray, "C1.4"); strcpy(d.noise, "S2-S3"); strcpy(d.updated, "07 Dec 2026 1400 GMT");
  uint8_t B[4][2] = {{2, 3}, {3, 3}, {3, 2}, {2, 1}};
  memcpy(d.band, B, sizeof B);
  solar = d;
}

bool solarSnap(SolarData& out) {
  portENTER_CRITICAL(&solarMux);
  out = solar;
  portEXIT_CRITICAL(&solarMux);
  return out.ok;
}

void setSolarStatus(const char* t) {
  portENTER_CRITICAL(&solarMux);
  strncpy(solarStatus, t, sizeof solarStatus - 1);
  solarStatus[sizeof solarStatus - 1] = 0;
  portEXIT_CRITICAL(&solarMux);
}

// core 0 (spot task). Plain HTTP on the boards without PSRAM (see lowMem()).
bool solarFetch() {
  bool tls = !lowMem();
  if (tls && !tlsBegin("solar")) { setSolarStatus("not enough free memory right now"); return false; }
  WiFiClient plain;
  WiFiClientSecure sec;
  sec.setInsecure();
  Client& c = tls ? (Client&)sec : (Client&)plain;
  c.setTimeout(8);
  bool ok = false;
  if (!c.connect("www.hamqsl.com", tls ? 443 : 80)) setSolarStatus("can't reach hamqsl.com");
  else {
    c.print("GET /solarxml.php HTTP/1.0\r\nHost: www.hamqsl.com\r\nUser-Agent: jeSDR-Companion-Display\r\n"
            "Connection: close\r\n\r\n");
    uint32_t t0 = millis();
    int st = httpHeaders(c, t0, 10000);
    if (st != 200) {
      char t[72];
      if (!tls && st >= 300 && st < 400) snprintf(t, sizeof t, "hamqsl.com wants HTTPS, which this board can't fit");
      else snprintf(t, sizeof t, "hamqsl.com answered %d", st);
      setSolarStatus(t);
    } else {
      SolarData d = {};
      char tag[64], text[28], bandName[12] = "", bandTime[8] = "";
      int tl = 0, xl = 0;
      bool inTag = false;
      while (millis() - t0 < 15000) {
        if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
        char ch = c.read();
        if (!inTag) {
          if (ch == '<') { inTag = true; tl = 0; text[xl] = 0; }
          else if (xl < (int)sizeof text - 1 && (xl || (ch != ' ' && ch != '\n' && ch != '\r' && ch != '\t'))) text[xl++] = ch;
          continue;
        }
        if (ch != '>') { if (tl < (int)sizeof tag - 1) tag[tl++] = ch; continue; }
        inTag = false;
        tag[tl] = 0;
        while (xl && (text[xl - 1] == ' ' || text[xl - 1] == '\n' || text[xl - 1] == '\r')) text[--xl] = 0;
        if (tag[0] == '/') {                     // closing tag: store what it held
          const char* n = tag + 1;
          if (!strcmp(n, "solarflux")) d.sfi = atoi(text);
          else if (!strcmp(n, "sunspots")) d.ssn = atoi(text);
          else if (!strcmp(n, "aindex")) d.a = atoi(text);
          else if (!strcmp(n, "kindex")) { d.k = atoi(text); d.ok = true; }
          else if (!strcmp(n, "xray")) { strncpy(d.xray, text, sizeof d.xray - 1); }
          else if (!strcmp(n, "signalnoise")) { strncpy(d.noise, text, sizeof d.noise - 1); }
          else if (!strcmp(n, "updated")) { strncpy(d.updated, text, sizeof d.updated - 1); }
          else if (!strcmp(n, "band")) {
            int bi = -1;
            for (int i = 0; i < 4; i++) if (!strcmp(bandName, SOLAR_BANDS[i])) bi = i;
            int ti = !strcmp(bandTime, "day") ? 0 : (!strcmp(bandTime, "night") ? 1 : -1);
            if (bi >= 0 && ti >= 0) d.band[bi][ti] = !strcasecmp(text, "Good") ? 3 : (!strcasecmp(text, "Fair") ? 2 : (!strcasecmp(text, "Poor") ? 1 : 0));
          }
        } else if (!strncmp(tag, "band ", 5)) {  // <band name="80m-40m" time="day">
          const char* a = strstr(tag, "name=\"");
          const char* b = strstr(tag, "time=\"");
          bandName[0] = bandTime[0] = 0;
          if (a) sscanf(a + 6, "%11[^\"]", bandName);
          if (b) sscanf(b + 6, "%7[^\"]", bandTime);
        }
        xl = 0;
        text[0] = 0;
      }
      if (d.ok) {
        portENTER_CRITICAL(&solarMux);
        solar = d;
        portEXIT_CRITICAL(&solarMux);
        setSolarStatus("");
        ok = true;
      } else setSolarStatus("hamqsl.com sent nothing usable");
    }
  }
  c.stop();
  if (tls) tlsEnd();
  return ok;
}
