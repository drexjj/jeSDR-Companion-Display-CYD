// HPSDR Protocol 1 client: the display drives a Hermes Lite 2 (or another openHPSDR P1 radio:
// Metis, Hermes, Angelia, Orion...) directly, with no jeSDR and no PC.
// (part of the firmware build unit: included by main.cpp, after cw_decoder.h)
//
// Receive: the radio is found on the network (port 1024: a broadcast, or the address in SETUP),
// its IQ stream is started at 48 kHz and fed to the spectrum and waterfall and to the receiver
// (web_audio.h / hp_demod.h: the speaker), and tuning, band, filters and the HL2's LNA gain (the
// IF GAIN tile) go to it as P1 command-and-control frames.
// Transmit: while on the air, one host packet goes out for each radio packet that comes in, so
// the 126 TX samples in each follow the radio's own clock (its TX buffer neither fills nor runs
// dry). Voice: MOX, and IQ from the microphones (hp_mod.h, Tab5). CW: the HL2's CWX mode, where
// the radio shapes the carrier itself and bit 0 of each I sample is the key (MOX stays 0), keyed
// by the keyer here (macros, typed text) or by the KEY button held (to tune). Forward and
// reflected power come back in the radio's frames: watts, SWR, the SWR guard.
// While SETUP's "Radio" says HPSDR, nothing jeSDR-only runs (rigctld, the console, TCI, the
// logbook and audio links).
//
// P1 in short (openHPSDR "Ethernet Protocol 1", which the HL2 follows):
//   discovery  host -> radio:1024  EF FE 02 + 60 x 00        reply EF FE 02|03(busy) MAC(6) ver id ...
//   start/stop host -> radio:1024  EF FE 04 01 (IQ on) | 00  (64 bytes)
//   host data  EF FE 01 02 seq(4)  + 2 x 512-byte frames: 7F 7F 7F, C0..C4, 63 x 8 bytes (TX audio, TX IQ)
//   radio data EF FE 01 06 seq(4)  + 2 x 512-byte frames: 7F 7F 7F, C0..C4, 63 x (I 24, Q 24, mic 16)
//   C0 = register address << 1 | MOX. 0x00: speed / duplex, 0x02: TX NCO, 0x04: RX1 NCO,
//   0x14 (HL2): C4 bit 6 set + bits 5..0 = LNA gain, 0..60 = -12..+48 dB.
//   0x12 (address 0x09): C1 bits 7..4 drive (0..15), C2 bit 3 the PA on.
//   0x1E (0x0f): C1 bit 0 CWX on.  0x20 (0x10): CW hang, C1 = ms >> 2, C2 bits 1..0 = ms & 3.
//   host samples: L 16, R 16 (unused: no codec on the HL2), I 16, Q 16, big-endian, 48 kHz.
//   radio replies: C0 bit 7 clear, C0 bits 6..3 the address: 1 = temperature (C1 C2) and forward
//   power (C3 C4), 2 = reverse power (C1 C2) and PA current (C3 C4); 12-bit ADC counts.
#pragma once

// (HPSDR_OK and hpsdrMode(): protos.h. Only the HPSDR build, tab5-hpsdr, has any of this.)

#if HPSDR_OK
bool ethUp();                                     // ui_tab5/usb_eth.h: a USB Ethernet adapter on the USB-A port
bool ethFind(IPAddress& ip);
#endif
namespace hp {
volatile uint32_t rxHz = 7074000, txHz = 7074000;
volatile int lna = 30;                            // 0..60 = -12..+48 dB (20 dB here)
volatile bool ccNow = false;                      // send the control frames at once
char boardName[24] = "HPSDR";
volatile bool streaming = false;
volatile uint32_t packets = 0, lost = 0;

// transmit
volatile int drive = 8;                           // 0..15 (the HL2 uses 4 bits)
volatile int wpm = 20;
volatile bool keyDown = false;                    // the KEY button held (CW mode)
volatile bool hlPtt = false, hlDot = false, hlDash = false;   // the radio's own PTT / key inputs (C0 bits 0..2)
volatile bool tuneOn = false;                     // TUNE: a carrier at TUNE power
volatile bool padKey = false;                     // the paddle keyer's key (below)
bool cwKey = false;                               // the text keyer's key (below)
volatile bool txOn = false;                       // on the air: TX packets going out
volatile bool voiceTx = false;                    // MOX (voice)
volatile bool txLatched = false;                  // stopped by a guard: wait for PTT / KEY up
char cwNext[160];                                 // text for the keyer, from the UI
volatile bool cwNew = false, cwStopReq = false, cwBusy = false;
char txWhy[48] = "";                              // why the last transmission was stopped
volatile uint16_t fwdRaw = 0, revRaw = 0, tempRaw = 0, curRaw = 0;

// the stream's rate: the SPAN when it's 96 or 192 kHz, else 48 kHz (register 0x00, C1 bits 1..0)
volatile uint32_t rate = 48000;
uint32_t wantRate() { uint32_t s = SPANS[S.spanIdx]; return s > 96000 ? 192000 : (s > 48000 ? 96000 : 48000); }

void tune(uint32_t hz) { rxHz = txHz = hz; ccNow = true; }
void tuneRx(uint32_t hz) { if (hz != rxHz) { rxHz = hz; ccNow = true; } }
void tuneTx(uint32_t hz) { if (hz != txHz) { txHz = hz; ccNow = true; } }
void setDrive(int pct) { drive = constrain((int)lroundf(pct * 15 / 100.0f), 0, 15); ccNow = true; }
void cwSend(const char* t) { strlcpy(cwNext, t, sizeof cwNext); cwNew = true; }
void cwStop() { cwStopReq = true; }
void keyManual(bool on) { keyDown = on; }
void setTune(bool on) { tuneOn = on; ccNow = true; }
void txAbort(const char* why) {                   // stop now; the next key-up re-arms
  strlcpy(txWhy, why, sizeof txWhy);
  txLatched = true;
  cwStopReq = true;
  keyDown = false;
  tuneOn = false;
}
bool txBusy() { return txOn || cwBusy || cwNew; }
bool cwKeyNow() { return txOn && isCwMode() && !tuneOn && (keyDown || padKey || cwKey); }   // the sidetone
bool cwTx() { return txOn && isCwMode() && !tuneOn; }
void setLna(int v) { lna = constrain(v, 0, 60); ccNow = true; }
int lnaDb() { return lna - 12; }

#if HPSDR_OK
WiFiUDP u;
IPAddress radio;
bool found = false;
uint32_t seqOut = 0, seqIn = 0, lastRxAt = 0, lastCcAt = 0;
uint8_t ccPhase = 0;
TaskHandle_t taskH = nullptr;
uint8_t pkt[1032];

void put32(uint8_t* p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

void sendTo(const IPAddress& ip, const uint8_t* b, size_t n) {
  u.beginPacket(ip, 1024);
  u.write(b, n);
  u.endPacket();
}

// find the radio: at the address in SETUP, or by a broadcast on the local network
bool discover() {
  uint8_t q[63] = {0xEF, 0xFE, 0x02};
  IPAddress host;
  bool uni = S.host.length() && host.fromString(S.host) && host != IPAddress(0, 0, 0, 0);
  IPAddress eh;
  if (ethUp() && ethFind(eh)) {                   // a cable to the radio comes first
    host = eh; uni = true;
    Serial.printf("[hpsdr] a radio answered on the Ethernet cable at %s\n", eh.toString().c_str());
  }
  for (int t = 0; t < 4; t++) {                   // the address in SETUP twice, then the broadcast
    IPAddress dst = (uni && t < 2) ? host : IPAddress(255, 255, 255, 255);
    sendTo(dst, q, sizeof q);
    uint32_t t0 = millis();
    while (millis() - t0 < 700) {
      int n = u.parsePacket();
      if (n > 0) {
        uint8_t r[64] = {0};
        int k = u.read(r, sizeof r);
        if (k >= 11 && r[0] == 0xEF && r[1] == 0xFE && (r[2] == 0x02 || r[2] == 0x03)) {
          static const char* const ID[] = {"Metis", "Hermes", "Griffin", "?", "Angelia", "Orion", "Hermes Lite"};
          uint8_t id = r[10];
          snprintf(boardName, sizeof boardName, "%s", id < 7 ? ID[id] : "HPSDR");
          Serial.printf("[hpsdr] %s at %s, gateware %u.%u%s\n", boardName, u.remoteIP().toString().c_str(), r[9], k > 0x15 ? r[0x15] : 0,
                        r[2] == 0x03 ? ": busy with another program (close it first)" : "");
          if (r[2] == 0x03) return false;
          radio = u.remoteIP();
          return true;
        }
      }
      vTaskDelay(pdMS_TO_TICKS(10));
    }
  }
  Serial.printf("[hpsdr] no radio answered%s or to a broadcast\n", uni ? (String(" at ") + S.host).c_str() : "");
  return false;
}

void startStop(bool on) {
  uint8_t s[64] = {0xEF, 0xFE, 0x04, (uint8_t)(on ? 0x01 : 0x00)};
  sendTo(radio, s, sizeof s);
}

// N2ADR filter board (inside most HL2s): the 7 "open collector" bits of register 0x00 go over I2C
// to its relays. Bits 0-5 pick one low-pass filter (160, 80, 60/40, 30/20, 17/15, 12/10 m) and
// bit 6 the 3 MHz high-pass that keeps AM broadcast out of the receiver. The HL2 wiki suggests no
// filter at all when receiving on 160 m (its regulators put a spur there through the filter coils).
// On an HL2 without the board the bits do nothing.
uint8_t ocBits(uint32_t hz);
// on the air: the low-pass for the TX frequency (160 m's too: bit 0), no high-pass, and the
// amplifier's line (SETUP > Amplifier keying)
uint8_t txOcBits(uint32_t hz) {
  uint8_t b = hz < 3000000 ? 0x01 : (ocBits(hz) & 0x3F);
  if (S.ampOcHp) b |= 1 << (S.ampOcHp - 1);
  return b;
}
uint8_t ocBits(uint32_t hz) {
  if (hz < 3000000) return 0x00;            // 160 m and below: receive straight through
  uint8_t lpf = hz <= 4000000  ? 0x02 :     // 80 m
                hz <= 7300000  ? 0x04 :     // 60 / 40 m
                hz <= 14350000 ? 0x08 :     // 30 / 20 m
                hz <= 21450000 ? 0x10 :     // 17 / 15 m
                                 0x20;      // 12 / 10 m (and anything above)
  return 0x40 | lpf;
}

// ---- CW keyer: text to key-down / key-up at 48 kHz (a dot is 1.2 / WPM seconds) ----
const char* morse(char c) {
  static const char* const AZ[26] = {".-", "-...", "-.-.", "-..", ".", "..-.", "--.", "....", "..", ".---", "-.-", ".-..", "--",
                                     "-.", "---", ".--.", "--.-", ".-.", "...", "-", "..-", "...-", ".--", "-..-", "-.--", "--.."};
  static const char* const D[10] = {"-----", ".----", "..---", "...--", "....-", ".....", "-....", "--...", "---..", "----."};
  if (c >= 'A' && c <= 'Z') return AZ[c - 'A'];
  if (c >= 'a' && c <= 'z') return AZ[c - 'a'];
  if (c >= '0' && c <= '9') return D[c - '0'];
  switch (c) {
    case '.': return ".-.-.-";  case ',': return "--..--";  case '?': return "..--..";  case '/': return "-..-.";
    case '=': return "-...-";   case '-': return "-....-";  case '+': return ".-.-.";   case '@': return ".--.-.";
    default: return nullptr;
  }
}
char cwText[160];
int cwLen = 0, cwPos = 0, cwGap = 0;
const char* cwElem = nullptr;
int32_t cwRemain = 0;
bool keyerLoad() {                                // the next mark or space; false when done
  int dot = 57600 / constrain((int)wpm, 5, 60);
  if (cwGap) { cwKey = false; cwRemain = cwGap * dot; cwGap = 0; return true; }
  if (cwElem && *cwElem) {
    char e = *cwElem++;
    cwKey = true;
    cwRemain = (e == '-' ? 3 : 1) * dot;
    cwGap = *cwElem ? 1 : 3;                      // between elements, or after the letter
    return true;
  }
  while (cwPos < cwLen) {
    char c = cwText[cwPos++];
    if (c == ' ') { cwKey = false; cwRemain = 4 * dot; return true; }   // 3 + 4 = a word space
    const char* m = morse(c);
    if (m) { cwElem = m; return keyerLoad(); }
  }
  return false;
}
inline bool keyerSample() {                       // one 48 kHz sample: key down?
  if (cwRemain <= 0 && !(cwBusy = keyerLoad())) return false;
  cwRemain--;
  return cwKey;
}

// ---- host packets: two frames, each carrying the next control register in turn, then 63 TX
// samples each (zeros, the microphone's IQ, or the CW key in bit 0 of I) ----
int16_t txI[126], txQ[126];
volatile uint32_t busyUs = 0;                     // time spent on the radio's packets (the log)
// the HL2's temperature, from its sensor's counts (pihpsdr's formula: a TMP36, 10 mV per degree)
float tempC() { return (3.26f * tempRaw / 4096.0f - 0.5f) / 0.01f; }
uint8_t ctlReg(uint8_t* c, bool mox, bool cw) {   // fills C0..C4, returns the phase used
  uint32_t want = wantRate();
  uint8_t ph = want != rate ? 0 : ccPhase++ % 7;   // a new rate: register 0x00 first
  memset(c, 0, 5);
  switch (ph) {
    case 0:                                          // rate, filters (DATA[23:17]), 1 RX, duplex
      c[0] = 0x00; c[1] = want == 192000 ? 0x02 : (want == 96000 ? 0x01 : 0x00);
      c[2] = (uint8_t)((txOn ? txOcBits(txHz) : ocBits(rxHz)) << 1); c[4] = 0x04;
      if (want != rate) { rate = want; Serial.printf("[hpsdr] IQ at %lu kHz\n", (unsigned long)(want / 1000)); }
      break;
    case 1: c[0] = 0x02; put32(c + 1, txHz); break;          // TX NCO
    case 2: c[0] = 0x04; put32(c + 1, rxHz); break;          // RX1 NCO
    case 3: c[0] = 0x14; c[4] = 0x40 | (lna & 0x3F); break;  // HL2 LNA gain
    case 4: {                                                // drive (TUNE: its own), PA on
      int d = tuneOn ? constrain((int)lroundf(S.tunePwrHp * 15 / 100.0f), 0, 15) : drive;
      c[0] = 0x12; c[1] = (uint8_t)(d << 4); c[2] = 0x08; break;
    }
    case 5: c[0] = 0x1E; c[1] = (cw && !tuneOn) ? 0x01 : 0x00; break;   // CWX: the radio shapes CW itself
    case 6: c[0] = 0x20; c[1] = (uint8_t)(S.hangHp >> 2); c[2] = S.hangHp & 3; break;   // CW hang (break-in delay)
  }
  if (mox) c[0] |= 0x01;
  return ph;
}
void sendPacket(bool samples) {
  memset(pkt, 0, sizeof pkt);
  pkt[0] = 0xEF; pkt[1] = 0xFE; pkt[2] = 0x01; pkt[3] = 0x02;
  put32(pkt + 4, seqOut++);
  bool cw = isCwMode();
  for (int f = 0; f < 2; f++) {
    uint8_t* b = pkt + 8 + f * 512;
    b[0] = b[1] = b[2] = 0x7F;
    ctlReg(b + 3, voiceTx, cw);
    if (!samples) continue;
    uint8_t* s = b + 8;
    for (int i = 0; i < 63; i++, s += 8) {
      int16_t I = txI[f * 63 + i], Q = txQ[f * 63 + i];
      s[4] = I >> 8; s[5] = I; s[6] = Q >> 8; s[7] = Q;      // L, R stay 0
    }
  }
  sendTo(radio, pkt, sizeof pkt);
  lastCcAt = millis();
}
void sendControl() { sendPacket(false); }

inline int32_t s24(const uint8_t* p) {
  int32_t v = (p[0] << 16) | (p[1] << 8) | p[2];
  return (v & 0x800000) ? v - 0x1000000 : v;
}

// ---- the S-meter: the power in the receive passband, as an SDR program measures it ----
// The IQ is shifted so the passband's center sits at 0 Hz, then an 8th-order Butterworth low-pass
// (four biquads on I and on Q) as wide as the filter keeps the passband (a station 1 kHz past the
// edge of a 2.7 kHz filter is about 40 dB down); its average power every 100 ms, in dB of full
// scale, less the LNA
// gain (the way pihpsdr reads the HL2), plus SETUP's S-meter offset, is dBm. S9 is -73 dBm
// (-93 dBm above 30 MHz); rig.strength is dB over S9, as Hamlib's STRENGTH.
float smRe = 1, smIm = 0, smStRe = 1, smStIm = 0; // the shift: a rotating phasor (no trig per sample)
struct Bq { float b0, b1, b2, a1, a2, zr1, zr2, zi1, zi2; };
Bq smBq[4];                                       // the low-pass
float smSum = 0;
int smN = 0;
int smLo = 1, smHi = 0, smMode = -1;              // what the filter was set for
void smSetup() {
  int lo, hi;
  rxPassbandHz(lo, hi);                           // (with the shift and RIT)
  if (!strcmp(rig.mode, "DIGI")) { lo = pbShift + ritNow(); hi = lo + (rig.passband > 0 ? rig.passband : 2700); }   // DIGI is USB here
  if (lo == smLo && hi == smHi) return;
  smLo = lo; smHi = hi;
  float w = -2 * (float)M_PI * ((lo + hi) / 2.0f) / 48000;
  smStRe = cosf(w); smStIm = sinf(w);
  float half = (hi - lo) / 2.0f;
  if (half < 100) half = 100;
  float w0 = 2 * (float)M_PI * half / 48000, cw = cosf(w0), sw = sinf(w0);
  for (int k = 0; k < 4; k++) {                   // Butterworth: Q of each pole pair
    float q = 1 / (2 * cosf((2 * k + 1) * (float)M_PI / 16));
    float al = sw / (2 * q), a0 = 1 + al;
    smBq[k] = {(1 - cw) / 2 / a0, (1 - cw) / a0, (1 - cw) / 2 / a0, -2 * cw / a0, (1 - al) / a0, 0, 0, 0, 0};
  }
}
inline void smSample(float I, float Q) {
  if (smHi < smLo) smSetup();                     // (the first sample)
  float r = I * smRe - Q * smIm, i = I * smIm + Q * smRe;
  float nr = smRe * smStRe - smIm * smStIm;
  smIm = smRe * smStIm + smIm * smStRe;
  smRe = nr;
  for (int k = 0; k < 4; k++) {                   // (transposed direct form II)
    Bq& b = smBq[k];
    float yr = b.b0 * r + b.zr1;  b.zr1 = b.b1 * r - b.a1 * yr + b.zr2;  b.zr2 = b.b2 * r - b.a2 * yr;
    float yi = b.b0 * i + b.zi1;  b.zi1 = b.b1 * i - b.a1 * yi + b.zi2;  b.zi2 = b.b2 * i - b.a2 * yi;
    r = yr; i = yi;
  }
  smSum += r * r + i * i;                         // (float: the P4's FPU has no doubles)
  if (++smN < 4800) return;                       // 100 ms
  float p = smSum / smN;
  smSum = 0; smN = 0;
  float m = sqrtf(smRe * smRe + smIm * smIm);     // keep the phasor at 1
  smRe /= m; smIm /= m;
  float dbm = 10 * log10f(p + 1e-20f) - lnaDb() + S.smCal;
  int s9 = rxHz > 30000000 ? -93 : -73;
  int v = constrain((int)lroundf(dbm - s9), DB_MIN, DB_MAX);
  rig.strength = v;
  rig.strengthOk = true;
  if (!txOn) pushSample(v, false);
  smSetup();                                      // the mode or filter may have changed
}

// 96 kHz -> 48 kHz for the receiver and the S-meter: a 23-tap half-band low-pass (Kaiser), every
// second output kept; 192 kHz takes two. True (and I, Q replaced) on the samples that go on.
float hbH[23];
bool hbReady = false;
struct Half {
  float r[46], i[46];
  int p = 0, ph = 0;
  bool step(float& I, float& Q);
};
Half hb1, hb2;
bool Half::step(float& I, float& Q) {
  float* hbR = r; float* hbI = i;
  int& hbP = p; int& hbPh = ph;
  if (!hbReady) {
    double s = 0, b = 7, i0b = 0;
    auto i0 = [](double x) { double r = 1, t = 1; for (int k = 1; k < 25; k++) { t *= (x / (2 * k)) * (x / (2 * k)); r += t; } return r; };
    i0b = i0(b);
    for (int k = 0; k < 23; k++) {
      double t = k - 11, v = t == 0 ? 0.5 : sin(M_PI * t / 2) / (M_PI * t), r = (k - 11) / 11.0;
      hbH[k] = (float)(v * i0(b * sqrt(1 - r * r)) / i0b);
      s += hbH[k];
    }
    for (int k = 0; k < 23; k++) hbH[k] = (float)(hbH[k] / s);
    hbReady = true;
  }
  hbR[hbP] = hbR[hbP + 23] = I;
  hbI[hbP] = hbI[hbP + 23] = Q;
  if (++hbP == 23) hbP = 0;
  if ((hbPh ^= 1)) return false;
  const float *a = hbR + hbP, *c = hbI + hbP;
  float r0 = 0, r1 = 0, q0 = 0, q1 = 0;             // (two sums each: the FPU's adds overlap)
  for (int k = 0; k < 22; k += 2) { r0 += hbH[k] * a[k]; r1 += hbH[k + 1] * a[k + 1]; q0 += hbH[k] * c[k]; q1 += hbH[k + 1] * c[k + 1]; }
  I = r0 + r1 + hbH[22] * a[22];
  Q = q0 + q1 + hbH[22] * c[22];
  return true;
}

// ---- the HL2's key input (SETUP > HL2 key input): a straight key, or paddles into an iambic
// keyer (mode B), clocked at 48 kHz from the radio's own packets ----
int padState = 0, padRemain = 0;                  // 0 idle, 1 an element, 2 the gap after it
bool padDah = false, ditMem = false, dahMem = false;
uint32_t padAcc = 0;
void padStart(bool dah, int dot) {
  padDah = dah; padKey = true; padState = 1; padRemain = (dah ? 3 : 1) * dot;
  if (dah) dahMem = false; else ditMem = false;
}
void padSample(bool dot, bool dash) {
  int d = 57600 / constrain((int)wpm, 5, 60);
  if (S.keyHp == 1) { padKey = dot || dash; padState = 0; return; }   // straight key: either contact
  if (S.keyHp == 3) { bool t = dot; dot = dash; dash = t; }
  if (padState) {                                 // squeezes and taps during an element are remembered
    if (padDah && dot) ditMem = true;
    if (!padDah && dash) dahMem = true;
  }
  switch (padState) {
    case 0: if (dot) padStart(false, d); else if (dash) padStart(true, d); break;
    case 1: if (--padRemain <= 0) { padKey = false; padState = 2; padRemain = d; } break;
    case 2:
      if (--padRemain > 0) break;
      if (padDah) { if (ditMem || dot) padStart(false, d); else if (dahMem || dash) padStart(true, d); else padState = 0; }
      else        { if (dahMem || dash) padStart(true, d); else if (ditMem || dot) padStart(false, d); else padState = 0; }
      break;
  }
}
bool padBusy() { return S.keyHp && (padState || padKey || hlDot || hlDash); }

// a radio packet: 2 x 63 IQ samples into the spectrum (the IQ is centered on the RX1 NCO), and
// the radio's readings
void onPacket(const uint8_t* p) {
  uint32_t seq = ((uint32_t)p[4] << 24) | (p[5] << 16) | (p[6] << 8) | p[7];
  if (seqIn && seq != seqIn + 1) lost++;
  seqIn = seq;
  iqRate = rate;
  ddsHz = rxHz;
  tciStreamVfo = rxHz;
  for (int f = 0; f < 2; f++) {
    const uint8_t* b = p + 8 + f * 512;
    if (b[0] != 0x7F || b[1] != 0x7F || b[2] != 0x7F) continue;
    hlPtt = b[3] & 0x01; hlDash = b[3] & 0x02; hlDot = b[3] & 0x04;   // the radio's PTT and key inputs
    if (S.keyHp && isCwMode()) {                   // the keyer: 63 samples at the stream's rate, at 48 kHz
      padAcc += 63 * 48000;
      while (padAcc >= rate) { padAcc -= rate; padSample(hlDot, hlDash); }
    } else if (padKey || padState) { padKey = false; padState = 0; }
    if (!(b[3] & 0x80)) {
      uint8_t a = (b[3] >> 3) & 0x0F;
      uint16_t hi = (b[4] << 8) | b[5], lo = (b[6] << 8) | b[7];
      if (a == 1) { tempRaw = hi; fwdRaw = lo; }
      else if (a == 2) { revRaw = hi; curRaw = lo; }
    }
    const uint8_t* s = b + 8;
    int stages = rate == 192000 ? 2 : (rate == 96000 ? 1 : 0);
    uint32_t now = millis();                       // (once for the 63 samples)
    for (int i = 0; i < 63; i++, s += 8) {
      float I = s24(s) / 8388608.0f, Q = s24(s + 3) / 8388608.0f;
      iqComplexAt(I, Q, now);                      // spectrum, waterfall, CW decoder (at the stream's rate)
      if (stages >= 1 && !hb1.step(I, Q)) continue;   // the rest is at 48 kHz: halved, filtered,
      if (stages == 2 && !hb2.step(I, Q)) continue;   // once at 96 kHz, twice at 192
      if (!txOn) smSample(I, Q);                   // the S-meter (48 kHz)
      hpAudioIq(I, Q);                             // the speaker (Tab5): copied to the receiver's task (48 kHz)
    }
  }
  packets++;
}

volatile uint32_t hpRxBusyUs = 0;                 // (web_audio.h) the receiver task's time, for the log

// HL2 power from its ADC counts, as pihpsdr does: ((counts - 6) / 4095 x 3.3 V)^2 / 1.4
float watts(uint16_t raw) {
  float v = (raw > 6 ? raw - 6 : 0) / 4095.0f * 3.3f;
  return v * v / 1.4f;
}

// transmit: what's wanted, the guards, and the readings (every pass of the task)
uint32_t txStartAt = 0, txTailUntil = 0, keyOnAt = 0, swrHighSince = 0, meterAt = 0;
int txCredit = 0;                                 // TX samples owed to the radio (see the task)
void txPoll() {
  uint32_t now = millis();
  bool cw = isCwMode();
  if (cwStopReq) { cwStopReq = false; cwNew = false; cwLen = cwPos = cwGap = 0; cwElem = nullptr; cwRemain = 0; cwBusy = false; }
  if (cwNew && !txLatched) {                      // new keyer text: start it
    strlcpy(cwText, cwNext, sizeof cwText);
    cwNew = false;
    cwLen = strlen(cwText); cwPos = cwGap = 0; cwElem = nullptr; cwRemain = 0; cwBusy = true;
  }
  bool tuning = tuneOn;
  bool wantVoice = tuning || (!cw && (hpPttWanted() || (hlPtt && S.keyHp)));   // (the radio's PTT input too)
  bool wantCw = cw && !tuning && (keyDown || cwBusy || padBusy());
  if (txLatched && !wantVoice && !keyDown && !cwBusy && !padBusy()) txLatched = false;   // all keys up: armed again
  if (txLatched) wantVoice = wantCw = false;
  bool want = wantVoice || wantCw;
  if (want && !txOn) {                            // on the air
    txOn = true; txStartAt = keyOnAt = now; swrHighSince = 0; txWhy[0] = 0;
    ccPhase = 0;                                  // register 0 first: the filter and amplifier lines
    if (wantVoice) { if (!tuning) hpTxKeyed(true); voiceTx = true; }
    Serial.printf("[hpsdr] TX %s on %lu Hz, drive %d/15%s\n", tuning ? "TUNE" : (wantVoice ? "voice" : "CW"), (unsigned long)txHz,
                  tuning ? (int)lroundf(S.tunePwrHp * 15 / 100.0f) : (int)drive, S.ampOcHp ? ", amplifier keyed" : "");
  }
  if (txOn && voiceTx && !wantVoice) { voiceTx = false; txTailUntil = now + 60; }   // MOX off, then a short tail
  if (txOn && !voiceTx && wantVoice) { if (!tuning) hpTxKeyed(true); voiceTx = true; }   // pressed again in the tail
  if (txOn && !voiceTx && !want) {
    if (!txTailUntil) txTailUntil = now + (cw ? S.hangHp + 100 : 60);   // CW: past the radio's own hang
    if ((int32_t)(now - txTailUntil) >= 0) {
      txOn = false; txTailUntil = 0;
      hpTxKeyed(false);
      Serial.printf("[hpsdr] TX off%s%s\n", txWhy[0] ? ": " : "", txWhy);
    }
  } else if (want) txTailUntil = 0;
  // guards
  if (txOn && want) {
    if (now - txStartAt > 5UL * 60 * 1000) txAbort("TX stopped: 5 minutes on the air");
    else if (now - lastRxAt > 250) txAbort("TX stopped: the radio stopped answering");
  }
  // readings, ten times a second (not in the first 20 ms: the HL2's first words aren't readings)
  bool air = txOn && (voiceTx || cwKey || keyDown);
  if (now - meterAt >= 100) {
    meterAt = now;
    float w = -1, swr = -1;
    if (txOn && now - keyOnAt > 20) {
      float f = watts(fwdRaw), r = watts(revRaw);
      w = f;
      if (f > 0.05f) {
        float rho = sqrtf(r / f);
        swr = rho < 0.99f ? (1 + rho) / (1 - rho) : 99;
      }
      if (swr > 5 && air) {                       // the HL2's own limit, whatever SETUP says
        if (!swrHighSince) swrHighSince = now;
        else if (now - swrHighSince > 300) { char t[48]; snprintf(t, sizeof t, "TX stopped: SWR %.1f", swr); txAbort(t); guardNotice(t); }
      } else swrHighSince = 0;
    }
    if (rig.ptt != txOn) { rig.ptt = txOn; dMeter = dHeader = true; updateLed(); }
    if (txOn) { rig.watts = w; rig.swr = swr; dMeter = true; }
    else if (rig.watts >= 0 || rig.swr >= 0) { rig.watts = -1; rig.swr = -1; dMeter = true; }
  }
}

// the 126 TX samples of the next host packet
void txFill() {
  bool hold = S.ampOcHp && millis() - txStartAt < S.ampDlyHp;   // the amplifier's relays settling: no RF yet
  if (voiceTx && tuneOn) {                        // TUNE: a steady carrier on the TX frequency
    for (int i = 0; i < 126; i++) { txI[i] = hold ? 0 : 29490; txQ[i] = 0; }
    return;
  }
  if (voiceTx) {
    hpTxFill(txI, txQ, 126);
    if (hold) { memset(txI, 0, sizeof txI); memset(txQ, 0, sizeof txQ); }
    return;
  }
  bool cw = isCwMode();
  for (int i = 0; i < 126; i++) {
    bool k = cw && !txLatched && !hold && (keyDown || padKey || keyerSample());
    txI[i] = k ? 1 : 0;                           // CWX: bit 0 of I is the key
    txQ[i] = 0;
  }
}

void task(void*) {
  u.begin(1025);
  uint8_t in[1040];
  for (;;) {
    if (WiFi.status() != WL_CONNECTED && !ethUp()) {   // (the cable needs no Wi-Fi)
      streaming = found = false;
      setOnline(false);
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!found) {
      setOnline(false);
      if (!discover()) { vTaskDelay(pdMS_TO_TICKS(3000)); continue; }
      found = true;
      seqIn = 0;
      startStop(true);
      sendControl();
      lastRxAt = millis();
      Serial.printf("[hpsdr] streaming IQ at %lu kHz, RX %lu Hz, LNA %+d dB\n", (unsigned long)(rate / 1000), (unsigned long)rxHz, lnaDb());
    }
    for (int k = 0; k < 96; k++) {                 // what's waiting (380 packets a second at 48 kHz, 1520 at 192)
      int n = u.parsePacket();
      if (n <= 0) break;
      int got = u.read(in, sizeof in);
      if (got == 1032 && in[0] == 0xEF && in[1] == 0xFE && in[2] == 0x01 && in[3] == 0x06) {
        uint32_t t0 = micros();
        onPacket(in);
        busyUs += micros() - t0;
        lastRxAt = millis();
        if (!streaming) { streaming = true; setOnline(true); }
        if (txOn) {                                // on the air: TX samples (always 48 kHz) as the radio's
          txCredit += (int)(252 * 48000 / rate);   // own clock sends RX samples: one packet out for each
          while (txCredit >= 252) { txCredit -= 252; txFill(); sendPacket(true); }   // in (2 in at 96 kHz, 4 at 192)
        } else txCredit = 0;
      }
    }
    txPoll();
    if (!txOn && (ccNow || millis() - lastCcAt > 25)) { ccNow = false; sendControl(); }
    else if (txOn && millis() - lastCcAt > 30) { txFill(); sendPacket(true); }   // radio packets late: keep it fed
    if (millis() - lastRxAt > 3000) {             // the radio went quiet: find it again
      Serial.println("[hpsdr] no IQ for 3 s: looking for the radio again");
      streaming = found = false;
      setOnline(false);
    }
    vTaskDelay(1);
  }
}

void begin() {
  if (!hpsdrMode() || taskH) return;
  rxHz = txHz = rig.freq;
  lna = constrain((int)lroundf(CTL[C_IFG].value * 60 / 100), 0, 60);
  CTL[C_AGC].value = S.agcHp;                    // AGC and FILTER are the display's own (web_audio.h);
  CTL[C_AGC].known = true;                       // AGC starts where it was left (MED at first)
  CTL[C_DRIVE].value = S.driveHp / 100.0f; CTL[C_DRIVE].known = true;   // and the TX controls
  CTL[C_MIC].value = S.micHp / 100.0f;     CTL[C_MIC].known = true;
  CTL[C_WPM].value = S.wpmHp;              CTL[C_WPM].known = true;
  CTL[C_NR].value = S.nrHp;   CTL[C_NR].on = S.nrHp > 0;   CTL[C_NR].known = true;   // the noise tools
  CTL[C_NB].on = S.nbHp;      CTL[C_NB].known = true;
  CTL[C_NOTCH].on = S.anfHp;  CTL[C_NOTCH].known = true;
  CTL[C_SQL].value = S.sqlHp / 100.0f; CTL[C_SQL].known = true;
  CTL[C_COMP].value = S.compHp; CTL[C_COMP].on = S.compHp > 0; CTL[C_COMP].known = true;   // the speech processor
  setDrive(S.driveHp);
  wpm = S.wpmHp;
  xTaskCreatePinnedToCore(task, "hpsdr", 6144, nullptr, 2, &taskH, 0);
}
#else
void begin() {}
#endif
}  // namespace hp
