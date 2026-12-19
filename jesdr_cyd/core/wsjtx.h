// FT8/FT4 decodes from jeSDR over the WSJT-X UDP protocol, and replies to it (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ----- FT8 / FT4 decodes from jeSDR (WSJT-X UDP protocol) -----
// jeSDR sends WSJT-X style UDP messages to the addresses set in its
// More > Logging programs. Messages are Qt QDataStream, big-endian:
//   magic 0xADBCCBDA, schema, type, id, then the payload.
//   type 1 Status: dial freq (u64), mode (utf8) ...
//   type 2 Decode: new (bool), time (ms since midnight), snr (i32), dt (double),
//                  df (u32), mode (utf8), message (utf8), low confidence (bool)
//   type 3 Clear
const int FT8_MAX = 40;
IPAddress wsjtFrom;              // jeSDR's address and port, learned from its packets
uint16_t wsjtFromPort = 0;
char wsjtId[32] = "jeSDR";
int decSel = -1;                 // selected decode (ring index), -1 = none
char decStatus[48] = "";
uint32_t decStatusAt = 0;
Ft8Decode ft8[FT8_MAX];
int ft8Head = 0;
bool ft8Dirty = false;
uint64_t wsjtDial = 0;
char wsjtMode[12] = "";

class QReader {
 public:
  QReader(const uint8_t* p, int n) : p_(p), n_(n), i_(0), ok(true) {}
  uint8_t u8() { if (i_ + 1 > n_) { ok = false; return 0; } return p_[i_++]; }
  uint32_t u32() {
    if (i_ + 4 > n_) { ok = false; return 0; }
    uint32_t v = ((uint32_t)p_[i_] << 24) | ((uint32_t)p_[i_ + 1] << 16) | ((uint32_t)p_[i_ + 2] << 8) | p_[i_ + 3];
    i_ += 4;
    return v;
  }
  uint64_t u64() { uint64_t hi = u32(); return (hi << 32) | u32(); }
  double f64() { uint64_t v = u64(); double d; memcpy(&d, &v, 8); return d; }
  void str(char* out, int max) {
    out[0] = 0;
    uint32_t len = u32();
    if (!ok || len == 0xFFFFFFFF) return;              // null string
    if (i_ + (int)len > n_) { ok = false; return; }
    int c = min((int)len, max - 1);
    memcpy(out, p_ + i_, c);
    out[c] = 0;
    i_ += len;
  }
 private:
  const uint8_t* p_;
  int n_, i_;
 public:
  bool ok;
};

const char* ft8ModeName(const char* m) {
  if (!strcmp(m, "~")) return "FT8";
  if (!strcmp(m, "+")) return "FT4";
  return m;
}

void ft8Clear() {
  ft8Count = 0;
  ft8Head = 0;
  ft8Unseen = false;
  ft8Dirty = dCtl = true;
}

void parseWsjtx(const uint8_t* b, int n) {
  QReader r(b, n);
  if (r.u32() != 0xADBCCBDA) return;
  r.u32();                                             // schema
  uint32_t type = r.u32();
  char id[32];
  r.str(id, sizeof id);
  if (r.ok && id[0]) { strncpy(wsjtId, id, sizeof wsjtId - 1); }
  if (!r.ok) return;
  if (type == 1) {                                     // status
    uint64_t dial = r.u64();
    char mode[12];
    r.str(mode, sizeof mode);
    if (!r.ok) return;
    if (dial != wsjtDial || strcmp(mode, wsjtMode)) {
      wsjtDial = dial;
      strncpy(wsjtMode, mode, sizeof wsjtMode - 1);
      ft8Dirty = true;
    }
  } else if (type == 2) {                              // decode
    r.u8();                                            // new
    uint32_t ms = r.u32();
    int32_t snr = (int32_t)r.u32();
    double dt = r.f64();
    uint32_t df = r.u32();
    Ft8Decode d;
    r.str(d.mode, sizeof d.mode);
    r.str(d.msg, sizeof d.msg);
    bool low = r.u8() != 0;
    if (!r.ok && !d.msg[0]) return;                    // older senders may omit trailing fields
    d.ms = ms;
    d.snr = (int16_t)constrain(snr, -99, 99);
    d.dt10 = (int16_t)constrain((int)lround(dt * 10), -99, 99);
    d.df = (uint16_t)min(df, (uint32_t)9999);
    d.lowConf = low;
    ft8Learn(d.msg);
    ft8[ft8Head] = d;
    ft8Head = (ft8Head + 1) % FT8_MAX;
    if (ft8Count < FT8_MAX) ft8Count++;
    if (decSel == ft8Head) decSel = -1;             // its slot was just reused
    ft8Unseen = screen != SCR_DECODES;
    ft8Dirty = dCtl = true;
  } else if (type == 3) {                              // clear
    ft8Clear();
  }
}

void pollUdp() {
  if (DEMO_MODE || WiFi.status() != WL_CONNECTED) { udpStarted = false; return; }
  if (!udpStarted) {
    IPAddress group;
    if (strlen(WSJTX_MULTICAST) && group.fromString(WSJTX_MULTICAST)) udp.beginMulticast(group, WSJTX_UDP_PORT);
    else udp.begin(WSJTX_UDP_PORT);
    udpStarted = true;
  }
  static uint8_t buf[1024];
  for (int k = 0; k < 8; k++) {
    int n = udp.parsePacket();
    if (n <= 0) break;
    if (n > (int)sizeof buf) { udp.flush(); continue; }
    n = udp.read(buf, sizeof buf);
    if (n > 0) { wsjtFrom = udp.remoteIP(); wsjtFromPort = udp.remotePort(); parseWsjtx(buf, n); }
  }
}

void demoDecodes() {                                   // a few sample lines for DEMO_MODE
  static uint32_t last = 0;
  static int k = 0;
  if (strncmp(curMode(), "FT", 2)) return;
  if (millis() - last < 2500) return;
  last = millis();
  const char* msgs[] = {"CQ K1ABC FN42", "W9XYZ K1ABC -12", "CQ DX JA1QRZ PM95", "K1ABC W9XYZ R-08",
                        "CQ POTA N0CALL EN34", "VK2DEF G4HIJ IO91", "W9XYZ K1ABC RR73", "CQ EA8ZZ IL18"};
  Ft8Decode d;
  time_t now = time(nullptr);
  d.ms = (uint32_t)((now % 86400) / 15 * 15) * 1000;
  d.snr = (int16_t)random(-22, 10);
  d.dt10 = (int16_t)random(-5, 12);
  d.df = (uint16_t)random(300, 2700);
  strcpy(d.mode, "~");
  strncpy(d.msg, msgs[k++ % 8], sizeof d.msg - 1);
  d.msg[sizeof d.msg - 1] = 0;
  d.lowConf = random(10) == 0;
  ft8Learn(d.msg);
  ft8[ft8Head] = d;
  ft8Head = (ft8Head + 1) % FT8_MAX;
  if (ft8Count < FT8_MAX) ft8Count++;
  ft8Unseen = screen != SCR_DECODES;
  ft8Dirty = dCtl = true;
}

// WSJT-X "Reply" (type 4): the same message GridTracker sends when you click a decode
void sendWsjtReply(const Ft8Decode& d) {
  uint8_t b[200];
  int o = 0;
  auto u32 = [&](uint32_t v) { b[o++] = v >> 24; b[o++] = v >> 16; b[o++] = v >> 8; b[o++] = v; };
  auto str = [&](const char* t) { uint32_t n = strlen(t); u32(n); memcpy(b + o, t, n); o += n; };
  u32(0xADBCCBDA); u32(2); u32(4);
  str(wsjtId);
  u32(d.ms);
  u32((uint32_t)(int32_t)d.snr);
  double dt = d.dt10 / 10.0;
  uint64_t dv; memcpy(&dv, &dt, 8);
  u32((uint32_t)(dv >> 32)); u32((uint32_t)dv);
  u32(d.df);
  str(d.mode);
  str(d.msg);
  b[o++] = d.lowConf ? 1 : 0;
  b[o++] = 0;                                       // keyboard modifiers
  udp.beginPacket(wsjtFrom, wsjtFromPort);
  udp.write(b, o);
  udp.endPacket();
}
