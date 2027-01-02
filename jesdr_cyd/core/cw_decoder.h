// CW decoder (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// CW decoder (runs in the TCI task on core 0)
//
// The strongest tone inside the receive passband is found from the FFT, mixed
// down to 0 Hz and summed over 5 ms blocks (a ~200 Hz wide filter). The block
// envelope is compared with adaptive signal / noise levels; mark and space
// lengths are sorted into dots, dashes and gaps by two self-tuning clusters, so
// the speed follows the sender (about 8 to 50 WPM).
// ============================================================================
volatile bool cwOn = false;
volatile bool cwLocked = false;          // a usable signal is being decoded
volatile float cwToneHz = NAN;           // tone offset from the IQ center (IQ domain)
volatile float cwDitBlocks = 12;         // dit length in 5 ms blocks
char cwOut[128];                         // decoded text ring
volatile uint32_t cwOutCount = 0;
const float CW_BLOCK_MS = 5.0f;
const float CW_SEARCH_HZ = 1000.0f;   // fallback search window around the dial

struct MorseEntry { const char* code; char ch; };
const MorseEntry MORSE[] = {
  {".-", 'A'}, {"-...", 'B'}, {"-.-.", 'C'}, {"-..", 'D'}, {".", 'E'}, {"..-.", 'F'}, {"--.", 'G'},
  {"....", 'H'}, {"..", 'I'}, {".---", 'J'}, {"-.-", 'K'}, {".-..", 'L'}, {"--", 'M'}, {"-.", 'N'},
  {"---", 'O'}, {".--.", 'P'}, {"--.-", 'Q'}, {".-.", 'R'}, {"...", 'S'}, {"-", 'T'}, {"..-", 'U'},
  {"...-", 'V'}, {".--", 'W'}, {"-..-", 'X'}, {"-.--", 'Y'}, {"--..", 'Z'},
  {"-----", '0'}, {".----", '1'}, {"..---", '2'}, {"...--", '3'}, {"....-", '4'},
  {".....", '5'}, {"-....", '6'}, {"--...", '7'}, {"---..", '8'}, {"----.", '9'},
  {".-.-.-", '.'}, {"--..--", ','}, {"..--..", '?'}, {"-..-.", '/'}, {"-...-", '='},
  {"-....-", '-'}, {".-.-.", '+'}, {".--.-.", '@'},
};

// task-private state
float cwNcoRe = 1, cwNcoIm = 0, cwStepRe = 1, cwStepIm = 0, cwCurTone = 0;
float cwAccRe = 0, cwAccIm = 0;
int cwAccN = 0;
float cwAvg[FFT_N];                      // time-averaged power spectrum for tone tracking
float cwSig = 0, cwNoise = 0;
float cwDot = 12, cwDash = 36;           // cluster centers, in blocks
bool cwKey = false, cwWordSpaced = true, cwWasOn = false;
int cwRun = 0, cwPend = 0;
char cwCode[8];
int cwCodeLen = 0;

void cwEmit(char c) {
  cwOut[cwOutCount % sizeof(cwOut)] = c;
  cwOutCount = cwOutCount + 1;
}

void cwEndChar() {
  if (!cwCodeLen) return;
  cwCode[cwCodeLen] = 0;
  char c = '*';
  for (const MorseEntry& m : MORSE) if (!strcmp(m.code, cwCode)) { c = m.ch; break; }
  cwEmit(c);
  cwCodeLen = 0;
  cwWordSpaced = false;
}

// Speed: the last 16 mark lengths are split into a short (dot) and a long
// (dash) group with a 1-D two-means split; that follows the sender within a
// few elements at any speed. If all recent marks are alike, the old estimate stays.
float cwMarks[16];
int cwMarkN = 0, cwMarkIdx = 0;

void cwUpdateSpeed() {
  float v[16];
  int n = cwMarkN;
  for (int i = 0; i < n; i++) v[i] = cwMarks[i];
  for (int i = 1; i < n; i++) { float t = v[i]; int k = i - 1; while (k >= 0 && v[k] > t) { v[k + 1] = v[k]; k--; } v[k + 1] = t; }
  float best = -1, lo = 0, hi = 0;
  for (int split = 1; split < n; split++) {          // maximize the between-group variance
    float s1 = 0, s2 = 0;
    for (int i = 0; i < split; i++) s1 += v[i];
    for (int i = split; i < n; i++) s2 += v[i];
    float m1 = s1 / split, m2 = s2 / (n - split);
    float score = (float)split * (n - split) * (m2 - m1) * (m2 - m1);
    if (score > best) { best = score; lo = m1; hi = m2; }
  }
  if (best > 0 && hi > 2.0f * lo) { cwDot = lo; cwDash = hi; }
  cwDot = constrain(cwDot, 3.0f, 30.0f);              // ~80 .. 8 WPM
  if (cwDash < 2.0f * cwDot) cwDash = 3.0f * cwDot;
  cwDitBlocks = 0.5f * (cwDot + cwDash / 3.0f);
}

void cwMarkEnded(int m) {
  if (m < 1) return;
  cwMarks[cwMarkIdx] = m;
  cwMarkIdx = (cwMarkIdx + 1) % 16;
  if (cwMarkN < 16) cwMarkN++;
  cwUpdateSpeed();
  char sym = m < 0.5f * (cwDot + cwDash) ? '.' : '-';
  if (cwCodeLen < 7) cwCode[cwCodeLen++] = sym;
  else cwCodeLen = 0;                                  // garbage, start over
}

void cwBlock(float power) {
  float a = sqrtf(power);
  if (cwNoise <= 0) { cwNoise = a; cwSig = a; }
  if (a > cwSig) cwSig += 0.4f * (a - cwSig);    else cwSig += 0.004f * (a - cwSig);     // fast attack, ~1 s decay
  if (a < cwNoise) cwNoise += 0.2f * (a - cwNoise); else cwNoise += 0.0015f * (a - cwNoise);
  bool valid = cwSig > 3.0f * cwNoise;                 // ~10 dB above the noise
  cwLocked = valid;
  float thr = cwNoise + 0.5f * (cwSig - cwNoise);
  bool on = valid && a > (cwKey ? thr * 0.75f : thr); // hysteresis

  if (on == cwKey) { cwRun += cwPend + 1; cwPend = 0; }
  else if (++cwPend >= 2) {                            // 10 ms debounce
    if (cwKey) cwMarkEnded(cwRun);
    cwKey = on;
    cwRun = cwPend;
    cwPend = 0;
  }
  if (!cwKey) {
    float dit = cwDitBlocks;
    if (cwCodeLen && cwRun > 2.0f * dit) cwEndChar();
    if (!cwWordSpaced && cwRun > 5.0f * dit) { cwEmit(' '); cwWordSpaced = true; }
  }
}

inline void cwSample(float I, float Q) {
  if (!cwOn) { cwWasOn = false; return; }
  if (!cwWasOn) {                                      // fresh start
    cwWasOn = true;
    cwSig = cwNoise = 0; cwKey = false; cwRun = cwPend = 0; cwCodeLen = 0; cwMarkN = cwMarkIdx = 0;
    for (int k = 0; k < FFT_N; k++) cwAvg[k] = 0;
    cwAccRe = cwAccIm = 0; cwAccN = 0; cwToneHz = NAN; cwLocked = false;
  }
  float tone = cwToneHz;
  if (isnan(tone)) return;
  if (tone != cwCurTone) {
    cwCurTone = tone;
    float w = -2.0f * (float)M_PI * tone / iqRate;
    cwStepRe = cosf(w); cwStepIm = sinf(w);
  }
  cwAccRe += I * cwNcoRe - Q * cwNcoIm;                // mix the tone down to 0 Hz
  cwAccIm += I * cwNcoIm + Q * cwNcoRe;
  float nr = cwNcoRe * cwStepRe - cwNcoIm * cwStepIm;
  cwNcoIm = cwNcoRe * cwStepIm + cwNcoIm * cwStepRe;
  cwNcoRe = nr;
  int blockN = iqRate / 200;                           // 5 ms
  if (++cwAccN >= blockN) {
    cwBlock(cwAccRe * cwAccRe + cwAccIm * cwAccIm);
    cwAccRe = cwAccIm = 0;
    cwAccN = 0;
    float g = 1.5f - 0.5f * (cwNcoRe * cwNcoRe + cwNcoIm * cwNcoIm);   // keep the NCO on the unit circle
    cwNcoRe *= g; cwNcoIm *= g;
  }
}

// strongest bin in [fLo, fHi] (IQ-domain Hz); returns the peak-to-noise ratio
float cwPeak(float fLo, float fHi, float binHz, int& kb) {
  int b0 = (int)ceilf(fLo / binHz), b1 = (int)floorf(fHi / binHz);
  float pmax = 0;
  kb = 0;
  for (int b = b0; b <= b1; b++) {
    if (b <= -FFT_N / 2 || b >= FFT_N / 2) continue;
    float p = cwAvg[b < 0 ? b + FFT_N : b];
    if (p > pmax) { pmax = p; kb = b; }
  }
  float sum = 0;                                       // noise: everything except the peak +-2 bins
  int n = 0;
  for (int b = b0; b <= b1; b++) {
    if (b <= -FFT_N / 2 || b >= FFT_N / 2 || abs(b - kb) <= 2) continue;
    sum += cwAvg[b < 0 ? b + FFT_N : b];
    n++;
  }
  if (n < 3 || pmax <= 0) return 0;
  return pmax / (sum / n + 1e-30f);
}

// follow the CW signal: the strongest tone in the passband, or within
// +-CW_SEARCH_HZ of the dial when the passband holds nothing clear
void cwTrack() {
  if (!cwOn) return;
  for (int k = 0; k < FFT_N; k++) cwAvg[k] += 0.25f * (pwShared[k] - cwAvg[k]);
  float binHz = (float)iqRate / FFT_N;
  double center = ddsHz > 0 ? (double)ddsHz : (double)rig.freq;
  float dialOff = (float)((double)rig.freq - center);
  int lo, hi;
  passbandHz(lo, hi);
  float pLo = dialOff + min(lo, -150), pHi = dialOff + max(hi, 150);
  float wLo = dialOff - CW_SEARCH_HZ, wHi = dialOff + CW_SEARCH_HZ;
  if (S.inv) { float t = -pHi; pHi = -pLo; pLo = t; t = -wHi; wHi = -wLo; wLo = t; }
  int kb;
  float ratio = cwPeak(pLo, pHi, binHz, kb);
  if (ratio < 10) ratio = cwPeak(wLo, wHi, binHz, kb);
  if (ratio < 10) return;                               // nothing clear: keep the last tone
  float pk = cwAvg[kb < 0 ? kb + FFT_N : kb];
  float f = kb * binHz;
  float cur = cwToneHz;
  if (isnan(cur) || fabsf(f - cur) > 2.5f * binHz) {
    if (!isnan(cur)) {                                 // stay on the current signal unless it faded
      int cb = (int)lroundf(cur / binHz);
      if (cb > -FFT_N / 2 && cb < FFT_N / 2 && cwAvg[cb < 0 ? cb + FFT_N : cb] * 4 > pk) return;
    }
    cwToneHz = f;
  } else {
    cwToneHz = cur + 0.3f * (f - cur);
  }
}

// now: millis(), read once per packet by a caller with many samples (the HPSDR radio at 96 kHz)
inline void iqComplexAt(float I, float Q, uint32_t now) {
  iqLastMs = now;
  iqSamples++;
  cwSample(I, Q);
  if (!collecting) {
    if (fftPending || now - lastFftMs < WF_LINE_MS) return;
    collecting = true;
    fftFill = 0;
  }
  fRe[fftFill] = I * win[fftFill];
  fIm[fftFill] = Q * win[fftFill];
  if (++fftFill == FFT_N) {
    collecting = false;
    lastFftMs = now;
    runFft();
  }
}
inline void iqComplex(float I, float Q) { iqComplexAt(I, Q, millis()); }

inline void tciBinByte(uint8_t ch) {
  if (wsMsgPos < 64) {
    binHdr[wsMsgPos] = ch;
    if (wsMsgPos == 63) {
      uint32_t h[16];
      memcpy(h, binHdr, 64);
      binIsIq = (h[6] == 0);
      binFmt = h[2] <= 3 ? h[2] : 3;
      binCh = h[7] ? h[7] : 2;
      if (binCh > 4) binCh = 2;
      binBps = binFmt == 0 ? 2 : (binFmt == 1 ? 3 : 4);
      if (h[1]) iqRate = h[1];
      smpPos = 0;
    }
    return;
  }
  if (!binIsIq || binCh < 2) return;
  smp[smpPos++] = ch;
  if (smpPos == binBps * binCh) {
    iqComplex(sampleAt(smp, binFmt), sampleAt(smp + binBps, binFmt));
    smpPos = 0;
  }
}

void wsFrameDone() {
  if (wsOpcode == 0x8) { tc.stop(); return; }                       // close
  if (wsOpcode == 0x9) { wsSend(0xA, wsCtrl, wsCtrlLen); return; }  // ping -> pong
  if (wsOpcode <= 0x2 && wsFin && wsMsgOp == 0x1) tciCmdLen = 0;    // end of text message
}

void wsFeed(const uint8_t* b, size_t n) {
  size_t i = 0;
  while (i < n) {
    if (!wsInPayload) {
      wsHdr[wsHdrPos++] = b[i++];
      if (wsHdrPos < 2) continue;
      uint8_t l7 = wsHdr[1] & 0x7F;
      int need = 2 + (l7 == 126 ? 2 : (l7 == 127 ? 8 : 0)) + ((wsHdr[1] & 0x80) ? 4 : 0);
      if (wsHdrPos < need) continue;
      uint64_t len = l7;
      int p = 2;
      if (l7 == 126) { len = ((uint64_t)wsHdr[2] << 8) | wsHdr[3]; p = 4; }
      else if (l7 == 127) { len = 0; for (int k = 0; k < 8; k++) len = (len << 8) | wsHdr[2 + k]; p = 10; }
      wsMasked = wsHdr[1] & 0x80;
      if (wsMasked) memcpy(wsMask, wsHdr + p, 4);
      wsFin = wsHdr[0] & 0x80;
      wsOpcode = wsHdr[0] & 0x0F;
      wsHdrPos = 0;
      wsPayLeft = len;
      wsFramePos = 0;
      if (wsOpcode == 0x1 || wsOpcode == 0x2) { wsMsgOp = wsOpcode; wsMsgPos = 0; }
      if (wsOpcode >= 0x8) wsCtrlLen = 0;
      if (len == 0) wsFrameDone();
      else wsInPayload = true;
    } else {
      size_t take = n - i;
      if (take > wsPayLeft) take = (size_t)wsPayLeft;
      for (size_t k = 0; k < take; k++) {
        uint8_t c = b[i + k];
        if (wsMasked) c ^= wsMask[(wsFramePos + k) & 3];
        if (wsOpcode >= 0x8) { if (wsCtrlLen < 125) wsCtrl[wsCtrlLen++] = c; }
        else if (wsMsgOp == 0x1) tciTextByte(c);
        else { tciBinByte(c); wsMsgPos++; }
      }
      i += take;
      wsFramePos += take;
      wsPayLeft -= take;
      if (wsPayLeft == 0) { wsInPayload = false; wsFrameDone(); }
    }
  }
}

bool tciConnect() {
  tc.stop();
  if (!tc.connect(tciHost, TCI_PORT, 1500)) return false;
  tc.setNoDelay(true);
  tc.setTimeout(1500);
  tc.printf("GET / HTTP/1.1\r\nHost: %s:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
            "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n",
            tciHost, TCI_PORT);
  String status = tc.readStringUntil('\n');
  if (status.indexOf(" 101") < 0) { tc.stop(); return false; }
  for (int i = 0; i < 40; i++) {                  // skip the rest of the HTTP headers
    String line = tc.readStringUntil('\n');
    if (line.length() <= 1) break;
  }
  wsHdrPos = 0; wsInPayload = false; wsMsgOp = 0; tciCmdLen = 0;
  collecting = false; ddsHz = 0; tciStreamVfo = 0;
  tciUp = true; tciReady = false; iqStarted = false; tciUpAt = millis();
  Serial.printf("[tci] connected to %s\n", tciHost);
  tciQTail = tciQHead;                            // drop stale commands
  return true;
}

void tciTask(void*) {
  static uint8_t buf[1460];
  for (;;) {
    if (tciRestart) { tc.stop(); tciUp = false; tciRestart = false; tciLastTry = 0; }
    if (!tciEnabled || WiFi.status() != WL_CONNECTED) {
      if (tc.connected()) tc.stop();
      tciUp = false;
      vTaskDelay(pdMS_TO_TICKS(200));
      continue;
    }
    if (!tc.connected()) {
      if (tciUp) { Serial.println("[tci] connection lost (waterfall stops until it reconnects)"); memReport("tci lost"); }
      tciUp = false;
      tciQTail = tciQHead;
      if (rig.online && millis() - tciLastTry > 5000) { tciLastTry = millis(); tciConnect(); }
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    int got = 0;
    { int av = tc.available(); if (av > tciBacklogMax) tciBacklogMax = av; }
    while (tc.available() > 0 && got < 16384) {
      int r = tc.read(buf, sizeof buf);
      if (r <= 0) break;
      wsFeed(buf, r);
      got += r;
    }
    if (tciUp) {
      bool ready = tciReady || millis() - tciUpAt > 1500;   // some servers send no READY
      if (ready && iqWanted && !iqStarted) tciStartIq();
      else if (!iqWanted && iqStarted) { tciSend("iq_stop:0;"); iqStarted = false; }
      while (tciQTail != tciQHead) {
        tciSend(tciOutQ[tciQTail]);
        tciQTail = (tciQTail + 1) % TCI_Q;
      }
    }
    vTaskDelay(1);
  }
}
