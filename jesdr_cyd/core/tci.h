// TCI client: IQ stream and FFT (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// TCI IQ stream -> FFT  (own task on core 0)
//
// A minimal streaming WebSocket client: frames are parsed byte by byte, so the
// 16 KB TCI IQ frames never have to fit in RAM at once.
// TCI binary frame = 64-byte header (receiver, sample_rate, format, codec, crc,
// length, type, channels, ...) + samples. type 0 = IQ. format 0 int16, 1 int24,
// 2 int32, 3 float32. The IQ spectrum is centered on the receiver's DDS frequency.
// ============================================================================
const int FFT_N = 1024;
float fRe[FFT_N], fIm[FFT_N], win[FFT_N];
float pwShared[FFT_N];                 // power spectrum handed to the UI
volatile bool fftPending = false;      // pwShared holds a frame the UI hasn't drawn
volatile uint32_t iqRate = IQ_SAMPLE_RATE;
volatile double ddsHz = 0;             // IQ center reported by TCI (0 = assume dial)
// The dial as the IQ stream knows it: TCI "vfo:0,0,<hz>" arrives in order with the IQ frames,
// so the waterfall built from those frames uses it, not rig.freq, which the display may learn
// earlier (its own tune) or later (rigctld polling) than the samples change. 0 = not known.
volatile uint32_t tciStreamVfo = 0;
volatile uint32_t iqSamples = 0;       // IQ samples received, for the rate in the log
volatile int tciBacklogMax = 0;        // most bytes waiting in the socket at once

volatile uint32_t iqLastMs = 0;
volatile bool tciEnabled = false;
volatile bool iqWanted = true;
volatile bool tciReady = false;
volatile bool tciRestart = false;
char tciHost[64] = RIG_HOST;

WiFiClient tc;
volatile bool tciUp = false;
bool iqStarted = false;

// commands from the UI to the TCI task (single producer / single consumer)
const int TCI_Q = 8;
char tciOutQ[TCI_Q][64];
volatile uint8_t tciQHead = 0, tciQTail = 0;

void tciQueue(const char* s) {
  if (DEMO_MODE) return;
  uint8_t n = (tciQHead + 1) % TCI_Q;
  if (n == tciQTail) return;
  strncpy(tciOutQ[tciQHead], s, 63);
  tciOutQ[tciQHead][63] = 0;
  tciQHead = n;
}
uint32_t tciUpAt = 0, tciLastTry = 0;

// websocket parser state
int wsHdrPos = 0;
uint8_t wsHdr[14];
bool wsInPayload = false, wsFin = false, wsMasked = false;
uint8_t wsMask[4], wsOpcode = 0, wsMsgOp = 0;
uint64_t wsPayLeft = 0, wsFramePos = 0;
size_t wsMsgPos = 0;
uint8_t wsCtrl[125];
int wsCtrlLen = 0;

// TCI text parser state
char tciCmd[96];
int tciCmdLen = 0;

// TCI binary (IQ) state
uint8_t binHdr[64];
bool binIsIq = false;
uint32_t binFmt = 3, binCh = 2, binBps = 4;
uint8_t smp[16];
uint32_t smpPos = 0;
int fftFill = 0;
bool collecting = false;
uint32_t lastFftMs = 0;

void wsSend(uint8_t opcode, const uint8_t* data, size_t len) {
  uint8_t buf[8 + 125];
  if (len > 125) len = 125;
  uint8_t key[4] = {(uint8_t)esp_random(), (uint8_t)esp_random(), (uint8_t)esp_random(), (uint8_t)esp_random()};
  buf[0] = 0x80 | opcode;
  buf[1] = 0x80 | (uint8_t)len;                  // client frames are always masked
  memcpy(buf + 2, key, 4);
  for (size_t i = 0; i < len; i++) buf[6 + i] = data[i] ^ key[i & 3];
  tc.write(buf, 6 + len);
}

void tciSend(const char* s) { wsSend(0x1, (const uint8_t*)s, strlen(s)); }

void tciStartIq() {
  char cmd[40];
  snprintf(cmd, sizeof cmd, "iq_samplerate:%d;", IQ_SAMPLE_RATE);
  tciSend(cmd);
  tciSend("iq_start:0;");
  iqStarted = true;
}

void tciSetOn(int id, const char* args) {        // "<rx>,true|false"
  const char* comma = strchr(args, ',');
  if (!comma || atoi(args) != 0) return;
  CTL[id].on = !strncasecmp(comma + 1, "true", 4);
  CTL[id].known = true;
  ctlTciDirty = true;
}

void tciSetOffset(int id, const char* args) {    // "<rx>,<hz>"
  const char* comma = strchr(args, ',');
  if (!comma || atoi(args) != 0) return;
  CTL[id].offset = atoi(comma + 1);
  CTL[id].known = true;
  ctlTciDirty = true;
}

void tciCommand(char* c) {
  while (*c == ' ' || *c == '\r' || *c == '\n') c++;
  if (!*c) return;
  char* colon = strchr(c, ':');
  if (!colon) {
    if (!strcasecmp(c, "ready")) tciReady = true;
    return;
  }
  *colon = 0;
  char* args = colon + 1;
  if (!strcasecmp(c, "dds")) {                    // dds:<rx>,<hz>
    char* comma = strchr(args, ',');
    if (comma && atoi(args) == 0) ddsHz = strtod(comma + 1, nullptr);
  } else if (!strcasecmp(c, "vfo")) {             // vfo:<rx>,<ch>,<hz>: jeSDR's dial, at once
    int rx = 0, ch = 0; long hz = 0;
    if (sscanf(args, "%d,%d,%ld", &rx, &ch, &hz) == 3 && rx == 0 && ch == 0 && hz > 100000) tciStreamVfo = (uint32_t)hz;
  } else if (!strcasecmp(c, "iq_samplerate")) {
    long r = atol(args);
    if (r > 0) iqRate = r;
  }
  else if (!strcasecmp(c, "rit_enable"))    tciSetOn(C_RIT, args);
  else if (!strcasecmp(c, "rit_offset"))    tciSetOffset(C_RIT, args);
  else if (!strcasecmp(c, "xit_enable"))    tciSetOn(C_XIT, args);
  else if (!strcasecmp(c, "xit_offset"))    tciSetOffset(C_XIT, args);
  else if (!strcasecmp(c, "rx_anf_enable")) tciSetOn(C_NOTCH, args);
  else if (!strcasecmp(c, "split_enable"))  tciSetOn(C_SPLIT, args);
}

inline void tciTextByte(uint8_t ch) {
  if (ch == ';') {
    tciCmd[tciCmdLen] = 0;
    tciCommand(tciCmd);
    tciCmdLen = 0;
  } else if (tciCmdLen < (int)sizeof(tciCmd) - 1) {
    tciCmd[tciCmdLen++] = (char)ch;
  }
}

inline float sampleAt(const uint8_t* d, uint32_t fmt) {
  switch (fmt) {
    case 0: { int16_t v; memcpy(&v, d, 2); return v / 32768.0f; }
    case 1: { int32_t v = d[0] | (d[1] << 8) | (d[2] << 16); if (v & 0x800000) v |= 0xFF000000; return v / 8388608.0f; }
    case 2: { int32_t v; memcpy(&v, d, 4); return v / 2147483648.0f; }
    default: { float v; memcpy(&v, d, 4); return v; }
  }
}

void fft(float* re, float* im, int n) {
  for (int i = 1, j = 0; i < n; i++) {
    int bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int len = 2; len <= n; len <<= 1) {
    float ang = -2.0f * (float)M_PI / len;
    float wr = cosf(ang), wi = sinf(ang);
    for (int i = 0; i < n; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int a = i + k, b = a + len / 2;
        float tr = re[b] * cr - im[b] * ci;
        float ti = re[b] * ci + im[b] * cr;
        re[b] = re[a] - tr; im[b] = im[a] - ti;
        re[a] += tr;        im[a] += ti;
        float ncr = cr * wr - ci * wi;
        ci = cr * wi + ci * wr;
        cr = ncr;
      }
    }
  }
}

void runFft() {
  fft(fRe, fIm, FFT_N);
  for (int k = 0; k < FFT_N; k++) pwShared[k] = fRe[k] * fRe[k] + fIm[k] * fIm[k];
  cwTrack();
  fftPending = true;
}
