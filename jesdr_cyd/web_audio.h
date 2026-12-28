// web_audio.h - radio audio both ways on boards with a codec (the M5Stack Tab5),
// over jeSDR's web interface: the same WebSocket and audio the browser's speaker
// button and "This device's mic" use.
//
//   Receive: we send "rxaudio on"; the radio sends binary frames
//            [3, 0, count lo, count hi, count x int16 LE], 16 kHz mono, after its NR/EQ.
//   Transmit: hold PTT: we send "txweb", then [2, 0, 320, 0, 320 x int16 LE] every
//            20 ms from the microphones; letting go sends "rx". jeSDR un-keys by itself
//            if the audio stops for 1.5 s or the connection drops, and only keys
//            "txweb" in the voice modes.
//   Where:   wss://<radio>:8443/ws (UI_TLS_PORT; jeSDR redirects other devices there
//            when HTTPS is on, the default), else ws://<radio>:8080/ws (UI_PORT).
//   Sign-in: only with WEBPASS on: POST /login "password=..." returns the jesdr_auth
//            cookie (valid 30 days), sent with the WebSocket request.
//
// Tab5 audio hardware (as M5Unified sets it up): one I2S port in full duplex, MCLK 30,
// BCLK 27, WS 29, data out 26 to the ES8388 (0x10), data in 28 from the ES7210 (0x40),
// both on the internal I2C bus (port 1, GPIO 31/32) that the display driver runs;
// the speaker amplifier is bit 1 of the PI4IOE5V6408 at 0x43.
#pragma once

#if defined(HAL_AUDIO_TAB5)
#include "driver/i2s_std.h"
#include "hp_demod.h"                            // HPSDR radios: the display demodulates their IQ
#include "hp_mod.h"                              // and makes their TX IQ from the microphones

namespace wa {
constexpr int RATE = 16000;
constexpr int FRAME = 320;                   // 20 ms: one I2S pass, one microphone frame
constexpr uint32_t RING = 32768;             // receive buffer, samples (2 s), in PSRAM
constexpr uint32_t MRING = 8192;             // microphone buffer, samples
constexpr uint32_t TARGET = RATE * 15 / 100; // play once 150 ms is buffered
constexpr int I2C_PORT = 1;
constexpr uint8_t ES8388 = 0x10, ES7210 = 0x40, IOEXP = 0x43;

int16_t* ring = nullptr;
volatile uint32_t wr = 0, rd = 0;
int16_t* mring = nullptr;
volatile uint32_t mwr = 0, mrd = 0;
i2s_chan_handle_t txh = nullptr, rxh = nullptr;
volatile bool up = false;          // connected and asked for audio
volatile bool primed = false;      // playing (enough buffered)
volatile bool wantPtt = false;     // PTT held on the screen
volatile bool keyed = false;       // "txweb" sent
volatile bool stateDirty = false;  // keyed / up changed: redraw the header and status line
volatile uint32_t underruns = 0;
char status[64] = "off";
char cookie[80] = "";              // "jesdr_auth=<64 hex>"
bool started = false;

void setStatus(const char* t) {
  strncpy(status, t, sizeof status - 1);
  status[sizeof status - 1] = 0;
  stateDirty = true;
}

// ---- codecs (register values from M5Unified's Tab5 support) ----
// Every write is checked and tried up to three times: after a restart that happened during a touch
// read (SETUP's "Radio" restarts on a tap) the shared bus can drop the first transfers, and a codec
// that missed its settings plays nothing.
int regErrs = 0;
bool reg(uint8_t addr, uint8_t r, uint8_t v) {
  for (int t = 0; t < 3; t++) {
    if (lgfx::i2c::writeRegister8(I2C_PORT, addr, r, v, 0, 400000).has_value()) return true;
    delay(2);
  }
  regErrs++;
  return false;
}
int rd8(uint8_t addr, uint8_t r) {             // -1: no answer
  auto v = lgfx::i2c::readRegister8(I2C_PORT, addr, r, 400000);
  return v.has_value() ? (int)v.value() : -1;
}
// what playing needs: the ES8388 powered with its DAC on and unmuted, the amplifier pin an output, on
bool codecsOk(char* why = nullptr, size_t n = 0) {
  int p = rd8(ES8388, 2), d = rd8(ES8388, 4), m = rd8(ES8388, 25), o = rd8(ES8388, 46);
  int dir = rd8(IOEXP, 0x03), out = rd8(IOEXP, 0x05), hz = rd8(IOEXP, 0x07);
  bool ok = p == 0x0A && d == 0x3C && m == 0x20 && o == 0x21 && dir >= 0 && (dir & 2) && out >= 0 && (out & 2) && hz >= 0 && !(hz & 2);
  if (why) snprintf(why, n, "ES8388 power %02X dac %02X mute %02X vol %02X, amp dir %02X out %02X hi-z %02X",
                    p & 0xFF, d & 0xFF, m & 0xFF, o & 0xFF, dir & 0xFF, out & 0xFF, hz & 0xFF);
  return ok;
}

void codecsOn() {
  regErrs = 0;
  reg(ES8388, 2, 0xFF);                        // all off first: a restart can leave it running
  reg(ES8388, 4, 0xC0);
  delay(10);
  static const uint8_t ES8388_ON[][2] = {
    {0, 0x80}, {0, 0x00}, {0, 0x00}, {0, 0x0E}, {1, 0x00},
    {2, 0x0A},          // chip power: all up
    {3, 0xFF},          // ADC power: all down (the ES7210 takes the microphones)
    {4, 0x3C},          // DAC power: up, LOUT1/ROUT1/LOUT2/ROUT2 on
    {5, 0x00}, {6, 0x00}, {7, 0x7C},
    {8, 0x00},          // I2S slave
    {23, 0x18},         // I2S, 16 bit
    {24, 0x00},         // MCLK ratio
    {25, 0x20},         // DAC unmute
    {26, 0x00}, {27, 0x00},   // DAC volume 0 dB
    {28, 0x08}, {29, 0x00}, {38, 0x00},
    {39, 0xB8}, {42, 0xB8},   // mixers
    {43, 0x08}, {45, 0x00},
    {46, 0x21}, {47, 0x21}, {48, 0x21}, {49, 0x21},   // output volumes
  };
  for (auto& p : ES8388_ON) reg(ES8388, p[0], p[1]);
  static const uint8_t ES7210_ON[][2] = {
    {0x00, 0xFF}, {0x00, 0x41}, {0x01, 0x1F}, {0x06, 0x00}, {0x07, 0x20}, {0x08, 0x10},
    {0x09, 0x30}, {0x0A, 0x30}, {0x20, 0x0A}, {0x21, 0x2A}, {0x22, 0x0A}, {0x23, 0x2A},
    {0x02, 0xC1}, {0x04, 0x01}, {0x05, 0x00}, {0x11, 0x60},
    {0x40, 0x42}, {0x41, 0x70}, {0x42, 0x70},
    {0x43, 0x1B}, {0x44, 0x1B}, {0x45, 0x00}, {0x46, 0x00},   // MIC1/2 gain
    {0x47, 0x00}, {0x48, 0x00}, {0x49, 0x00}, {0x4A, 0x00},
    {0x4B, 0x00}, {0x4C, 0xFF}, {0x01, 0x14},
  };
  for (auto& p : ES7210_ON) reg(ES7210, p[0], p[1]);
  // speaker amplifier (PI4IOE5V6408 pin 1): an output, not high-impedance, on
  int dir = rd8(IOEXP, 0x03), hz = rd8(IOEXP, 0x07), out = rd8(IOEXP, 0x05);
  if (dir >= 0) reg(IOEXP, 0x03, dir | 0x02); else regErrs++;
  if (hz >= 0)  reg(IOEXP, 0x07, hz & ~0x02); else regErrs++;
  if (out >= 0) reg(IOEXP, 0x05, out | 0x02); else regErrs++;
}

// set the codecs up and check that they took it, up to three times
bool codecsStart(const char* when) {
  char why[96];
  for (int a = 1; a <= 3; a++) {
    codecsOn();
    delay(5);
    if (codecsOk(why, sizeof why)) {
      Serial.printf("[audio] speaker chip set up (%s%s)\n", when, a > 1 ? ", needed another try" : "");
      return true;
    }
    Serial.printf("[audio] speaker chip try %d did not take (%d write errors): %s\n", a, regErrs, why);
    delay(50);
  }
  return false;
}

bool i2sBegin() {
  i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  cc.dma_desc_num = 6;
  cc.dma_frame_num = FRAME;
  cc.auto_clear = true;                     // silence if we fall behind
  if (i2s_new_channel(&cc, &txh, &rxh) != ESP_OK) return false;
  i2s_std_config_t sc = {};
  sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE);
  sc.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
  sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  sc.gpio_cfg.mclk = GPIO_NUM_30;
  sc.gpio_cfg.bclk = GPIO_NUM_27;
  sc.gpio_cfg.ws = GPIO_NUM_29;
  sc.gpio_cfg.dout = GPIO_NUM_26;
  sc.gpio_cfg.din = GPIO_NUM_28;
  if (i2s_channel_init_std_mode(txh, &sc) != ESP_OK || i2s_channel_init_std_mode(rxh, &sc) != ESP_OK) return false;
  return i2s_channel_enable(txh) == ESP_OK && i2s_channel_enable(rxh) == ESP_OK;
}

// ---- player: paces everything at 16 kHz through the I2S DMA ----
void playerTask(void*) {
  static int16_t out[FRAME * 2], in[FRAME * 2];
  for (;;) {
    float g = spkGain;                       // set by spkApply(): 100 % = x4, 50 % = x1, 10 % = x0.04
    uint32_t w = wr, r = rd;
    if (!primed && w - r >= TARGET) primed = true;
    if (w - r > TARGET + RATE * 4 / 10) r = w - TARGET;   // more than 0.4 s behind: catch up
    for (int i = 0; i < FRAME; i++) {
      int32_t v = 0;
      if (primed && !keyed) {
        if (r != w) v = (int32_t)(ring[r++ % RING] * g);
        else { primed = false; underruns++; }
      }
      v = constrain(v, -32767, 32767);
      out[2 * i] = out[2 * i + 1] = (int16_t)v;
    }
    rd = r;
    size_t n;
    i2s_channel_write(txh, out, sizeof out, &n, 200);
    if (i2s_channel_read(rxh, in, sizeof in, &n, 200) == ESP_OK && keyed) {
      uint32_t mw = mwr;
      for (int i = 0; i < FRAME; i++) {
        int32_t v = ((int32_t)in[2 * i] + in[2 * i + 1]);   // both microphones, x2 as M5Unified
        mring[mw++ % MRING] = (int16_t)constrain(v, -32767, 32767);
      }
      mwr = mw;
    }
  }
}

// ---- WebSocket client ----
WiFiClient plain;
WiFiClientSecure sec;
Client* c = nullptr;
// incoming frame parser
uint8_t hdr[14];
int hdrPos = 0;
uint64_t payLeft = 0, payPos = 0;
uint8_t op = 0, firstByte = 0, lo = 0;
bool audioFrame = false, haveLo = false;
uint8_t ctrl[125];
int ctrlLen = 0;

void sendFrame(uint8_t opcode, const uint8_t* d, size_t n) {
  uint8_t h[8];
  int hl = 0;
  h[hl++] = 0x80 | opcode;
  if (n < 126) h[hl++] = 0x80 | (uint8_t)n;
  else { h[hl++] = 0x80 | 126; h[hl++] = (uint8_t)(n >> 8); h[hl++] = (uint8_t)n; }
  uint32_t m = esp_random();
  uint8_t key[4] = {(uint8_t)m, (uint8_t)(m >> 8), (uint8_t)(m >> 16), (uint8_t)(m >> 24)};
  memcpy(h + hl, key, 4);
  hl += 4;
  static uint8_t buf[8 + 4 + 2 * FRAME + 4];
  if (hl + n > sizeof buf) return;
  memcpy(buf, h, hl);
  for (size_t i = 0; i < n; i++) buf[hl + i] = d[i] ^ key[i & 3];
  c->write(buf, hl + n);
}

void sendText(const char* t) { sendFrame(0x1, (const uint8_t*)t, strlen(t)); }

void sendMic() {
  static uint8_t f[4 + 2 * FRAME];
  f[0] = 2; f[1] = 0; f[2] = FRAME & 0xFF; f[3] = FRAME >> 8;
  uint32_t r = mrd;
  for (int i = 0; i < FRAME; i++) {
    int16_t v = mring[r++ % MRING];
    f[4 + 2 * i] = (uint8_t)v;
    f[5 + 2 * i] = (uint8_t)(v >> 8);
  }
  mrd = r;
  sendFrame(0x2, f, sizeof f);
}

void feed(const uint8_t* b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (payLeft == 0 && hdrPos < 14) {                     // header
      hdr[hdrPos++] = b[i];
      if (hdrPos < 2) continue;
      uint8_t l7 = hdr[1] & 0x7F;
      int need = 2 + (l7 == 126 ? 2 : (l7 == 127 ? 8 : 0)) + ((hdr[1] & 0x80) ? 4 : 0);
      if (hdrPos < need) continue;
      uint64_t len = l7;
      if (l7 == 126) len = ((uint64_t)hdr[2] << 8) | hdr[3];
      else if (l7 == 127) { len = 0; for (int k = 0; k < 8; k++) len = (len << 8) | hdr[2 + k]; }
      op = hdr[0] & 0x0F;
      hdrPos = 0;
      payLeft = len;
      payPos = 0;
      ctrlLen = 0;
      audioFrame = false;
      haveLo = false;
      if (len == 0 && op == 0x9) sendFrame(0xA, nullptr, 0);   // empty ping
      continue;
    }
    uint8_t v = b[i];                                       // payload (servers don't mask)
    if (op >= 0x8) { if (ctrlLen < 125) ctrl[ctrlLen++] = v; }
    else if (op == 0x2 || (op == 0x0 && audioFrame)) {
      if (payPos == 0) audioFrame = v == 3;                 // type 3: receive audio
      else if (audioFrame && payPos >= 4) {
        if (!haveLo) { lo = v; haveLo = true; }
        else {
          haveLo = false;
          uint32_t w = wr;
          if (w - rd < RING - 1) { ring[w % RING] = (int16_t)(lo | (v << 8)); wr = w + 1; }
        }
      }
    }
    payPos++;
    if (--payLeft == 0) {
      if (op == 0x9) sendFrame(0xA, ctrl, ctrlLen);         // ping: pong
      else if (op == 0x8) c->stop();                        // close
    }
  }
}

// read the status line and headers; returns the status, and the cookie or location if asked
int readHead(String* setCookie, String* location) {
  String st = netReadLine(c, 5000);                        // waits without spinning (core/jlog.h)
  int sp = st.indexOf(' ');
  int code = sp > 0 ? st.substring(sp + 1).toInt() : -1;
  for (int k = 0; k < 40; k++) {
    String h = netReadLine(c, 3000);
    h.trim();
    if (!h.length()) break;
    if (setCookie && h.startsWith("Set-Cookie:")) {
      int a = h.indexOf("jesdr_auth=");
      if (a >= 0) { int e = h.indexOf(';', a); *setCookie = h.substring(a, e < 0 ? h.length() : e); }
    }
    if (location && h.startsWith("Location:")) *location = h.substring(9);
  }
  return code;
}

bool openTo(bool tls) {
  if (c) c->stop();
  c = tls ? (Client*)&sec : (Client*)&plain;
  sec.setInsecure();                        // jeSDR makes its own certificate
  return c->connect(tciHost, tls ? 8443 : 8080);
}

// POST /login with the display's copy of the web password
bool login(bool tls) {
  if (!S.webPass.length()) { setStatus("jeSDR asks for its web password: set it on the web page"); return false; }
  if (!openTo(tls)) return false;
  String body = "password=";
  for (unsigned i = 0; i < S.webPass.length(); i++) {
    char ch = S.webPass[i];
    if (isalnum((unsigned char)ch)) body += ch;
    else { char e[4]; snprintf(e, sizeof e, "%%%02X", (uint8_t)ch); body += e; }
  }
  c->print(String("POST /login HTTP/1.1\r\nHost: ") + tciHost + "\r\nContent-Type: application/x-www-form-urlencoded\r\n"
           "Content-Length: " + body.length() + "\r\nConnection: close\r\n\r\n" + body);
  String ck, loc;
  readHead(&ck, &loc);
  c->stop();
  if (ck.length() && loc.indexOf("bad") < 0 && loc.indexOf("wait") < 0) {
    strncpy(cookie, ck.c_str(), sizeof cookie - 1);
    cookie[sizeof cookie - 1] = 0;
    return true;
  }
  setStatus(loc.indexOf("wait") >= 0 ? "jeSDR locked out sign-ins for a while" : "jeSDR refused the web password");
  return false;
}

bool connectWs() {
  for (int attempt = 0; attempt < 2; attempt++) {
    bool tls = true;
    if (!openTo(true)) { tls = false; if (!openTo(false)) { setStatus("can't reach jeSDR's web interface"); return false; } }
    c->print(String("GET /ws HTTP/1.1\r\nHost: ") + tciHost + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n" +
             (cookie[0] ? String("Cookie: ") + cookie + "\r\n" : String()) + "\r\n");
    int code = readHead(nullptr, nullptr);
    if (code == 101) {
      hdrPos = 0; payLeft = 0;
      sendText("fps 1");                    // the display has its own waterfall: few spectrum frames
      sendText("rxaudio on");
      wr = rd = 0;
      primed = false;
      setStatus(tls ? "connected (HTTPS)" : "connected");
      return true;
    }
    c->stop();
    if (code == 401 && attempt == 0 && login(tls)) continue;   // signed in: try again
    if (code != 401) { char t[48]; snprintf(t, sizeof t, "jeSDR answered %d", code); setStatus(t); }
    return false;
  }
  return false;
}

void netTask(void*) {
  static uint8_t buf[2048];
  uint32_t retryAt = 0, pingAt = 0;
  for (;;) {
    bool want = S.audio && !audioHold && WiFi.status() == WL_CONNECTED && tciHost[0];
    if (!want) {
      if (up) { if (keyed) sendText("rx"); c->stop(); up = false; keyed = false; stateDirty = true; }
      if (!S.audio) setStatus("off");
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    if (!up || !c->connected()) {
      if (up) { up = false; keyed = false; setStatus("connection lost, retrying"); }
      if ((int32_t)(millis() - retryAt) < 0) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }
      up = connectWs();
      stateDirty = true;
      if (!up) { retryAt = millis() + 10000; continue; }
      pingAt = millis();
    }
    int n = c->available();
    while (n > 0) {
      int k = c->read(buf, min(n, (int)sizeof buf));
      if (k <= 0) break;
      feed(buf, k);
      n = c->available();
    }
    if (wantPtt && !keyed) { mrd = mwr; sendText("txweb"); keyed = true; stateDirty = true; }
    else if (!wantPtt && keyed) { sendText("rx"); keyed = false; stateDirty = true; }
    while (keyed && mwr - mrd >= (uint32_t)FRAME) sendMic();
    if (millis() - pingAt > 5000) { pingAt = millis(); sendFrame(0x9, nullptr, 0); }   // keep-alive
    vTaskDelay(pdMS_TO_TICKS(4));
  }
}

// ---- HPSDR radios (core/hpsdr.h): no WebSocket; the radio's IQ is demodulated here into the ring ----
uint32_t hpFix = 0, hpDropped = 0, hpRepeated = 0;
float hpPeak = 0;
void hpOut(float v) {                                       // dm's output, 16 kHz
  if (fabsf(v) > hpPeak) hpPeak = fabsf(v);
  int16_t s = (int16_t)lroundf(v * 32767);
  uint32_t w = wr;
  if (primed && ++hpFix >= 800) {                           // the radio's clock and ours differ by some ppm:
    hpFix = 0;                                              // drop or repeat one sample in 800, unheard
    uint32_t fill = w - rd;
    if (fill > TARGET + RATE / 10) { hpDropped++; return; } // ahead
    if (fill < TARGET - RATE / 20 && fill < RING - 2) { ring[w % RING] = s; w++; hpRepeated++; }   // behind
  }
  if (w - rd >= RING - 1) return;
  ring[w % RING] = s;
  wr = w + 1;
}
dm::Mode hpMode() {
  const char* m = rig.mode;
  if (!strcmp(m, "LSB") || !strcmp(m, "DIGL") || !strncmp(m, "PKTLSB", 6)) return dm::M_LSB;
  if (!strcmp(m, "CW"))  return dm::M_CW;
  if (!strcmp(m, "CWR")) return dm::M_CWR;
  if (!strcmp(m, "AM"))  return dm::M_AM;
  if (!strcmp(m, "FM"))  return dm::M_FM;
  return dm::M_USB;                                         // USB, DIGI
}
void hpConfig() {                                           // mode, FILTER, AGC or Flip IQ changed: new filter
  dm::Cfg c;
  c.mode = hpMode();
  c.width = rig.passband;
  c.agc = (int)CTL[C_AGC].value;
  c.flip = S.inv;
  if (!dm::designed || c != dm::cfg) {
    dm::design(c);
    static const char* MN[] = {"USB", "LSB", "CW", "CWR", "AM", "FM"};
    Serial.printf("[audio] HPSDR receiver: %s, %d Hz, AGC %s%s\n", MN[c.mode], c.width, agcName(c.agc), c.flip ? ", IQ flipped" : "");
  }
}
}  // namespace wa

// ---- HPSDR receive: the radio's task (core 0, beside Wi-Fi) only copies each IQ sample into a
// ring (PSRAM); the receiver runs in its own task on core 1, beside the player, so a busy moment
// for one doesn't make the other drop the radio's packets ----
namespace hq {
constexpr uint32_t N = 16384;                              // 0.34 s of 48 kHz IQ
float* ring = nullptr;                                     // I, Q, I, Q...
volatile uint32_t wr = 0, rd = 0, dropped = 0;
}
void hpAudioIq(float I, float Q) {                         // (the radio's task)
  if (!hq::ring) return;
  uint32_t w = hq::wr;
  if (w - hq::rd >= hq::N) { hq::dropped = hq::dropped + 1; return; }   // the receiver is behind
  hq::ring[(w % hq::N) * 2] = I;
  hq::ring[(w % hq::N) * 2 + 1] = Q;
  hq::wr = w + 1;
}
void hpRxTask(void*) {                                     // the receiver (core 1)
  uint32_t cnt = 0;
  double pw = 0;
  for (;;) {
    uint32_t avail = hq::wr - hq::rd;
    if (!avail) { vTaskDelay(pdMS_TO_TICKS(2)); continue; }
    if (avail > 2048) avail = 2048;                         // ~43 ms at a time
    bool run = wa::started && dm::h1 && !wa::keyed;          // (not while the microphone is on the air)
    if (run && (!S.audio || audioHold)) {
      if (wa::up) { wa::up = false; wa::setStatus(S.audio ? "paused for the update" : "off"); }
      run = false;
    }
    if (run && !wa::up) { wa::up = true; wa::hpConfig(); wa::setStatus("the radio's IQ, demodulated here"); }
    else if (run) wa::hpConfig();                           // (cheap unless something changed)
    uint32_t r = hq::rd;
    for (uint32_t k = 0; k < avail; k++, r++) {
      float I = hq::ring[(r % hq::N) * 2], Q = hq::ring[(r % hq::N) * 2 + 1];
      if (!run) continue;
      dm::in(I, Q);
      pw += (double)I * I + (double)Q * Q;
      if (++cnt >= 480000) {                                // every 10 s, for the serial log
        Serial.printf("[audio] HL2 IQ %.0f dBFS, AGC gain %.0f dB, audio peak %.0f%% x speaker %.2f, buffer %lu ms, underruns %lu, drift fixes -%lu/+%lu, IQ dropped %lu\n",
                      10 * log10(pw / cnt + 1e-20), 20 * log10(dm::lastGain + 1e-9), wa::hpPeak * 100, (double)spkGain,
                      (unsigned long)((wa::wr - wa::rd) / 16), (unsigned long)wa::underruns,
                      (unsigned long)wa::hpDropped, (unsigned long)wa::hpRepeated, (unsigned long)hq::dropped);
        cnt = 0; pw = 0; wa::hpPeak = 0;
      }
    }
    hq::rd = r;
    vTaskDelay(1);                                          // let the screen run between chunks
  }
}

// ---- HPSDR transmit (core/hpsdr.h's task calls these) ----
bool hpPttWanted() { return wa::started && txm::gr && wa::wantPtt; }
uint32_t hpMicWait = 0;                                     // microphone samples still to buffer first
void hpTxKeyed(bool on) {
  if (!wa::started) return;
  if (on && txm::gr) {
    const char* m = rig.mode;
    txm::Mode tmode = !strcmp(m, "LSB") ? txm::T_LSB : !strcmp(m, "AM") ? txm::T_AM : !strcmp(m, "FM") ? txm::T_FM : txm::T_USB;
    txm::design(tmode, rig.passband);
    txm::micGain = powf(10, (S.micHp * 0.4f - 10) / 20);   // 0..100 % = -10..+30 dB
    txm::lastPeak = 0;
    wa::mrd = wa::mwr;                                      // fresh: only what's said from now
    hpMicWait = wa::RATE * 6 / 100;                         // buffer 60 ms before sending
  }
  if (!on && wa::keyed) Serial.printf("[audio] TX audio peak %.0f%% of full scale\n", txm::lastPeak * 100);
  wa::keyed = on;                                           // the player fills the mic ring while keyed
  wa::stateDirty = true;
}
// n (a multiple of 3) IQ samples at 48 kHz: n / 3 microphone samples through the modulator
void hpTxFill(int16_t* I, int16_t* Q, int n) {
  static uint32_t fix = 0;
  for (int i = 0; i + 2 < n; i += 3) {
    float m = 0;
    uint32_t fill = wa::mwr - wa::mrd;
    if (hpMicWait) { if (fill >= hpMicWait) hpMicWait = 0; }
    else if (fill == 0) hpMicWait = wa::RATE * 4 / 100;    // ran dry: buffer 40 ms again
    else {
      if (++fix >= 800 && fill > (uint32_t)wa::RATE / 5) { fix = 0; wa::mrd++; }   // the clocks: skip one in 800
      m = wa::mring[wa::mrd++ % wa::MRING] / 32768.0f;
    }
    float a[3], b[3];
    txm::in(m, a, b);
    for (int k = 0; k < 3; k++) { I[i + k] = (int16_t)lroundf(a[k] * 32767); Q[i + k] = (int16_t)lroundf(b[k] * 32767); }
  }
}

// ---- called from the sketch ----
void webAudioBegin() {
  if (wa::started) return;
  wa::ring = (int16_t*)heap_caps_malloc(wa::RING * 2, MALLOC_CAP_SPIRAM);
  wa::mring = (int16_t*)heap_caps_malloc(wa::MRING * 2, MALLOC_CAP_SPIRAM);
  if (!wa::ring || !wa::mring || !wa::i2sBegin()) { wa::setStatus("audio hardware didn't start"); Serial.println("[audio] the speaker hardware did not start"); return; }
  if (!wa::codecsStart("start")) wa::setStatus("the speaker chip didn't answer");
  wa::started = true;
  xTaskCreatePinnedToCore(wa::playerTask, "player", 4096, nullptr, 5, nullptr, 1);
  if (hpsdrMode()) {                              // no jeSDR link: the HPSDR task feeds the player
    hq::ring = (float*)heap_caps_malloc(hq::N * 2 * sizeof(float), MALLOC_CAP_SPIRAM);
    if (!hq::ring || !dm::alloc() || !txm::alloc()) { wa::setStatus("no memory for the receiver"); Serial.println("[audio] no memory for the HPSDR receiver"); return; }
    xTaskCreatePinnedToCore(hpRxTask, "hprx", 6144, nullptr, 2, nullptr, 1);
    Serial.println("[audio] speaker ready: playing the radio's IQ, demodulated here");
    dm::out = wa::hpOut;
    wa::setStatus("waiting for the radio");
    return;
  }
  xTaskCreatePinnedToCore(wa::netTask, "webaudio", 12288, nullptr, 2, nullptr, 0);
}

bool webAudioUp() { return wa::up; }
bool webAudioPlaying() { return wa::up && wa::primed; }
bool webAudioKeyed() { return wa::keyed; }
const char* webAudioStatus() { return wa::status; }
bool webAudioPoll() {                          // true when the header / status line should redraw
  // the UI task owns the shared I2C bus (touch, display): check the speaker chip from here,
  // every 5 s, and set it up again if it lost its settings
  static uint32_t checkAt = 0;
  if (wa::started && millis() - checkAt > 5000) {
    checkAt = millis();
    char why[96];
    if (!wa::codecsOk(why, sizeof why)) {
      Serial.printf("[audio] speaker chip lost its settings (%s): setting it up again\n", why);
      wa::codecsStart("again");
    }
  }
  if (!wa::stateDirty) return false;
  wa::stateDirty = false;
  return true;
}
void webAudioPtt(bool on) { wa::wantPtt = on; }

#else   // no codec on this board
void webAudioBegin() {}
void hpAudioIq(float, float) {}
bool hpPttWanted() { return false; }                  // no microphones: CW only
void hpTxKeyed(bool) {}
void hpTxFill(int16_t* I, int16_t* Q, int n) { memset(I, 0, n * 2); memset(Q, 0, n * 2); }
bool webAudioUp() { return false; }
bool webAudioPlaying() { return false; }
bool webAudioKeyed() { return false; }
const char* webAudioStatus() { return "this board has no speaker"; }
bool webAudioPoll() { return false; }
void webAudioPtt(bool) {}
#endif
