// hp_demod.h - the receiver for radios that send raw IQ (HPSDR P1: the Hermes Lite 2).
// jeSDR demodulates on the radio and sends audio; an HPSDR radio sends only IQ, so the display
// does what an SDR program would: 48 kHz IQ in, 16 kHz audio out to the speaker.
//
//   1. decimate: a 64-tap low-pass (+-8 kHz, about 80 dB down from 10 kHz) keeps every third
//      sample: 16 kHz complex, room for FM's +-5 kHz. All but FM then halve again: a 47-tap
//      half-band (60 dB from 4.7 kHz) to 8 kHz, as SSB, CW and AM (to 6 kHz wide) fit in +-4 kHz,
//      and everything after costs a quarter.
//   2. channel filter: a complex band-pass (Kaiser window, about 240 Hz transition, 60 dB stop
//      band: 127 taps at 8 kHz, FM 255 at 16 kHz) picks the sideband and width: USB 100 Hz..width,
//      LSB the mirror, CW / AM / FM centered on the dial.
//   3. demodulate: SSB and DIGI take the real part; CW mixes the signal at the dial up to a
//      600 Hz tone (CWR down from it); AM takes the envelope; FM the phase step, de-emphasized.
//   NB (before 1): a sample far above the recent average (an impulse: ignition, electric fences)
//      is blanked, with the 4 samples before it (a short delay) and 6 after.
//   ANF, NR (after 3): leaky normalized LMS predictors on the audio, 64 taps, 16 samples of delay
//      (as SDR programs' NR1 / ANF): ANF takes away what the recent past predicts (steady
//      carriers, tones); NR keeps only it (speech, CW), mixed in by the NR level (1..10).
//   SQL: the audio mutes (5 ms fades, 300 ms hang) below the level set (S0..S9+20 dB), measured
//      in the passband (core/hpsdr.h's S-meter).
//   5. 8 kHz back to 16 kHz for the speaker: zero-stuffing and a 47-tap half-band.
//   4. AGC (not FM): fast attack, then the decay of FAST / MED / SLOW. OFF holds a gain set
//      from the band's own noise, so the noise sits at about -40 dB as on a rig at full RF gain
//      and what's above it is louder; a soft limiter takes the strong ones. The noise is the
//      quietest 50 ms of the last 5 s (minimum statistics): speech pauses show it, and a strong
//      station doesn't lift it.
//
// Plain C++ (no Arduino) so it can be tested off the board. Single producer: the radio's task
// calls in() for each IQ sample; the output callback gets each audio sample, -1..1.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

namespace dm {
enum Mode { M_USB, M_LSB, M_CW, M_CWR, M_AM, M_FM };
enum Agc { A_OFF = 0, A_FAST = 2, A_SLOW = 3, A_MED = 5 };   // jeSDR's / Hamlib's AGC numbers

constexpr int IN_RATE = 48000, DECIM = 3, OUT_RATE = IN_RATE / DECIM;
constexpr int N1 = 64, N2 = 255, N2S = 127, NH = 47, NU = (NH + 1) / 2;
int dr = OUT_RATE / 2;                   // the rate the channel filter and demodulator run at (FM: 16 kHz)
int n2 = N2S;                            // its taps

// dot products with four sums in flight (an FPU add waits for the one before it otherwise)
static inline float dot(const float* a, const float* b, int n) {
  float s0 = 0, s1 = 0, s2 = 0, s3 = 0;
  int k = 0;
  for (; k + 4 <= n; k += 4) { s0 += a[k] * b[k]; s1 += a[k + 1] * b[k + 1]; s2 += a[k + 2] * b[k + 2]; s3 += a[k + 3] * b[k + 3]; }
  for (; k < n; k++) s0 += a[k] * b[k];
  return (s0 + s1) + (s2 + s3);
}
constexpr float CW_PITCH = 600;
constexpr float TARGET = 0.2f;           // AGC output level (of full scale)
float MAX_GAIN = 1e5f;                   // 100 dB: weaker than this, the noise stays below target
                                         // (the AGC threshold, SETUP: 60..120 dB)
constexpr float NOISE_AT = 0.01f;        // AGC OFF: where the band noise sits (-40 dB)

struct Cfg {
  Mode mode = M_USB;
  int width = 2700;                      // Hz: SSB 100..width, others +-width/2
  int shift = 0;                         // Hz: the passband moved (dragged on the panadapter)
  int agc = A_MED;
  bool flip = false;                     // the "Flip IQ" setting: conjugate the input
  bool operator!=(const Cfg& o) const {
    return mode != o.mode || width != o.width || shift != o.shift || agc != o.agc || flip != o.flip;
  }
};

// RIT: everything heard moves by ritHz before the filter (a rotation at 48 kHz), so the radio's
// receiver, and with it the panadapter, stay on the dial.
volatile float ritHz = 0;
float rotR = 1, rotI = 0, rotStepR = 1, rotStepI = 0, rotFor = 0;
int rotN = 0;

// manual notches (up to NNOTCH): complex pole-zero pairs at notchHz[k] from the dial (after RIT),
// about 80 Hz wide, before the channel filter. NAN: none.
constexpr int NNOTCH = 4;
volatile float notchHz[NNOTCH] = {NAN, NAN, NAN, NAN};
struct Notch { float zR = 1, zI = 0, r = 0.94f, f = NAN, x1r = 0, x1i = 0, y1r = 0, y1i = 0; int dr = 0; };
Notch notches[NNOTCH];

// about 12 KB, taken only when an HPSDR radio is in use (alloc()); the firmware gives internal RAM
void* (*memAlloc)(size_t) = malloc;
float *h1, *g2r, *g2i;                   // channel filter, time-reversed for an oldest-first dot product
float *x1r, *x1i, *x2r, *x2i;            // delay lines, written twice so a window is contiguous
float *hh, *xhr, *xhi;                   // the 16 -> 8 kHz half-band and its delay line
float *hu0, *hu1, *xu;                   // the 8 -> 16 kHz half-band (its two phases) and delay line
float* proto;                            // design scratch
bool alloc() {
  if (h1) return true;
  size_t n = N1 + 2 * N2 + 4 * N1 + 4 * N2 + N2 + NH + 4 * NH + 2 * NU + 2 * NU;
  float* b = (float*)memAlloc(n * sizeof(float));
  if (!b) return false;
  memset(b, 0, n * sizeof(float));
  g2r = b + N1; g2i = g2r + N2;
  x1r = g2i + N2; x1i = x1r + 2 * N1; x2r = x1i + 2 * N1; x2i = x2r + 2 * N2; proto = x2i + 2 * N2;
  hh = proto + N2; xhr = hh + NH; xhi = xhr + 2 * NH;
  hu0 = xhi + 2 * NH; hu1 = hu0 + NU; xu = hu1 + NU;
  h1 = b;                                // last: another task may be checking h1
  return true;
}
int p1 = 0, p2 = 0, ph = 0, phh = 0, pH = 0, pU = 0;
Cfg cfg;
bool designed = false;
// demodulator state
float nco = 0, prevR = 1, prevI = 0, dc = 0, deemph = 0, env = 0;
constexpr int NB_N = 100;                // 50 ms blocks, 5 s of them
int nbBlk = 400;                         // samples in 50 ms at the demodulator's rate
float blk[NB_N];                         // mean square of each block
int blkN = 0, blkFill = 0;
float blkSum = 0;
int blkCnt = 0;
float noise = 0;                         // band noise, RMS: the quietest block of the last 5 s
float testGain = 0;                      // tests only: a fixed gain, no limiter

// ---- the noise tools (set at any time; read sample by sample) ----
volatile bool nbOn = false, anfOn = false;
volatile int nrLevel = 0;                // 0 (off) .. 10
volatile int sqlThr = -999;              // dB over S9 (-999: off)
int (*sigLevel)() = nullptr;             // the passband level now, dB over S9 (the S-meter)

// noise blanker, at 48 kHz
constexpr int BL_DELAY = 4, BL_AFTER = 6;
constexpr float BL_K = 5;                // an impulse: this many times the average magnitude
float blAvg = 0, blR[BL_DELAY], blI[BL_DELAY];
int blP = 0, blHold = 0;
long blanked = 0;                        // (for the log)
inline void blank(float& I, float& Q) {
  float m = fabsf(I) + fabsf(Q);
  if (blAvg <= 0) blAvg = m + 1e-12f;
  if (m > BL_K * blAvg) { blHold = BL_DELAY + BL_AFTER; blanked++; }
  else blAvg += (m - blAvg) * 0.002f;    // ~10 ms (impulses are left out of it)
  float dr = blR[blP], di = blI[blP];
  blR[blP] = I; blI[blP] = Q;
  blP = (blP + 1) % BL_DELAY;
  if (blHold > 0) { blHold--; I = Q = 0; } else { I = dr; Q = di; }
}

// LMS predictor at 16 kHz (ANF: the error out; NR: the prediction out)
struct Lms {
  static constexpr int N = 64, D = 16, L = N + D;
  float w[N], x[2 * L];
  int p = 0;
  float pw = 1e-6f;                      // the input's power (normalizes the step)
  float run(float in, bool wantPrediction, float mu, float leak) {
    x[p] = x[p + L] = in;
    const float* h = x + p + 1;          // oldest .. newest: h[L-1] is in, h[N-1] is D samples back
    float y = dot(w, h, N);
    float e = in - y;
    pw += (in * in - pw) * 0.002f;
    float g = mu * e / (pw * N + 1e-9f);
    for (int k = 0; k < N; k++) w[k] = w[k] * leak + g * h[k];
    if (++p == L) p = 0;
    return wantPrediction ? y : e;
  }
};
Lms anfLms, nrLms;
float nrMu = 0.005f, nrLeak = 0.99990f;
// after the demodulator: ANF, then NR (both off: as it was)
inline float post(float a) {
  if (anfOn) a = anfLms.run(a, false, 0.01f, 0.99995f);
  int lv = nrLevel;
  if (lv > 0) { float y = nrLms.run(a, true, nrMu, nrLeak); a += (y - a) * (lv / 10.0f); }
  return a;
}
// squelch: a gain that fades between 0 and 1
float sqlG = 1;
int sqlHang = 0;
inline float squelch(float v) {
  int thr = sqlThr;
  if (thr <= -999 || !sigLevel) { sqlG = 1; return v; }
  int lv = sigLevel();
  if (lv >= thr) sqlHang = dr * 3 / 10;         // open (300 ms of hang)
  else if (lv < thr - 3 && sqlHang > 0) sqlHang--;
  float want = sqlHang > 0 ? 1.0f : 0.0f;
  sqlG += (want - sqlG) * (200.0f / dr);         // ~5 ms
  return v * sqlG;
}
float decay = 0.9998f;
float lastGain = 0;                      // for the log
void (*out)(float) = nullptr;

// Kaiser window: I0 by its power series
double i0(double x) {
  double s = 1, t = 1;
  for (int k = 1; k < 30; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < 1e-12 * s) break; }
  return s;
}
// windowed-sinc low-pass, cutoff fc (of the sample rate), unity gain at DC
void lowpass(float* h, int n, double fc, double beta) {
  int m = n - 1;
  double sum = 0, ib = i0(beta);
  for (int k = 0; k < n; k++) {
    double t = k - m / 2.0;
    double s = t == 0 ? 2 * fc : sin(2 * M_PI * fc * t) / (M_PI * t);
    double r = 2.0 * k / m - 1;
    double w = i0(beta * sqrt(1 - r * r)) / ib;
    h[k] = (float)(s * w);
    sum += h[k];
  }
  for (int k = 0; k < n; k++) h[k] = (float)(h[k] / sum);
}

void design(const Cfg& c) {
  cfg = c;
  if (!designed) {
    lowpass(h1, N1, 8000.0 / IN_RATE, 8.0);
    lowpass(hh, NH, 4000.0 / OUT_RATE, 6.0);       // half-bands: cutoff a quarter of 16 kHz
    static float hu[NH];
    lowpass(hu, NH, 4000.0 / OUT_RATE, 6.0);
    for (int k = 0; k < NU; k++) { hu0[k] = 2 * hu[2 * k]; hu1[k] = 2 * hu[2 * k + 1 < NH ? 2 * k + 1 : 0] * (2 * k + 1 < NH); }
    designed = true;
  }
  bool fm = c.mode == M_FM;
  dr = fm ? OUT_RATE : OUT_RATE / 2;
  n2 = fm ? N2 : N2S;
  nbBlk = dr / 20;
  double lo, hi;
  int w = c.width < 100 ? 100 : c.width;
  switch (c.mode) {
    case M_USB: lo = 100;  hi = w > 300 ? w : 300; break;
    case M_LSB: lo = -(w > 300 ? w : 300); hi = -100; break;
    default:    lo = -w / 2.0; hi = w / 2.0; break;
  }
  lo += c.shift; hi += c.shift;
  if (hi > 7000) hi = 7000;
  if (lo < -7000) lo = -7000;
  if (!fm) { if (hi > 3700) hi = 3700; if (lo < -3700) lo = -3700; }   // (8 kHz: +-4 kHz)
  if (hi - lo < 50) { double c0 = (hi + lo) / 2; lo = c0 - 25; hi = c0 + 25; }
  float* p = proto;
  lowpass(p, n2, (hi - lo) / 2 / dr, 6.0);
  double w0 = 2 * M_PI * (hi + lo) / 2 / dr;
  int m = (n2 - 1) / 2;
  for (int j = 0; j < n2; j++) {                    // h[k] = p[k] e^{+j w0 (k-m)}, read reversed
    g2r[j] = (float)(p[j] * cos(w0 * (j - m)));
    g2i[j] = (float)(-p[j] * sin(w0 * (j - m)));
  }
  memset(x2r, 0, 2 * N2 * sizeof(float)); memset(x2i, 0, 2 * N2 * sizeof(float)); p2 = 0;
  double tau = c.agc == A_FAST ? 0.05 : (c.agc == A_SLOW ? 1.0 : 0.25);
  decay = (float)exp(-1.0 / (dr * tau));
  blkCnt = 0; blkSum = 0;
}

// 8 kHz -> 16 kHz: two speaker samples for each one in
inline void up(float v) {
  if (!out) return;
  xu[pU] = xu[pU + NU] = v;
  if (++pU == NU) pU = 0;
  const float* u = xu + pU;                       // oldest first; the phases are read reversed
  float a = 0, b = 0;
  for (int k = 0; k < NU; k++) { a += hu0[NU - 1 - k] * u[k]; b += hu1[NU - 1 - k] * u[k]; }
  a = a > 1 ? 1 : (a < -1 ? -1 : a);               // (the filter can overshoot the limiter's peaks)
  b = b > 1 ? 1 : (b < -1 ? -1 : b);
  out(a);
  out(b);
}
inline void emit(float v) { if (dr == OUT_RATE) { if (out) out(v); } else up(v); }

// one sample out of the channel filter (8 kHz; FM 16 kHz)
inline void demod(float yr, float yi) {
  float a;
  switch (cfg.mode) {
    case M_USB: case M_LSB: a = yr; break;
    case M_CW: case M_CWR: {
      nco += (cfg.mode == M_CW ? 1 : -1) * (float)(2 * M_PI * CW_PITCH) / dr;
      if (nco > (float)M_PI) nco -= (float)(2 * M_PI);
      else if (nco < (float)-M_PI) nco += (float)(2 * M_PI);
      a = yr * cosf(nco) - yi * sinf(nco);
      break;
    }
    case M_AM: {
      float m = sqrtf(yr * yr + yi * yi);
      dc += (m - dc) * (8.0f / dr);                 // the carrier: about 1.3 Hz
      a = m - dc;
      break;
    }
    case M_FM: default: {
      float d = atan2f(yi * prevR - yr * prevI, yr * prevR + yi * prevI);   // phase step
      prevR = yr; prevI = yi;
      deemph += (d - deemph) * 0.111f;              // 300 Hz de-emphasis
      float v = post(deemph * 0.7f);                // ~3 kHz deviation at 1 kHz: about 0.25
      v = squelch(v);
      if (v > 1) v = 1; else if (v < -1) v = -1;
      if (out) out(v);
      return;
    }
  }
  a = post(a);                                      // ANF, NR
  float g, m = fabsf(a);
  blkSum += a * a;
  if (++blkCnt == nbBlk) {
    blk[blkN] = blkSum / nbBlk;
    blkN = (blkN + 1) % NB_N;
    if (blkFill < NB_N) blkFill++;
    float mn = blk[0];
    for (int k = 1; k < blkFill; k++) if (blk[k] < mn) mn = blk[k];
    noise = sqrtf(mn);
    blkSum = 0; blkCnt = 0;
  }
  if (testGain > 0) { emit(a * testGain); return; }
  if (cfg.agc == A_OFF) {
    float n = noise > NOISE_AT / MAX_GAIN ? noise : NOISE_AT / MAX_GAIN;
    g = NOISE_AT / n;
  } else {
    if (m > env) env += (m - env) * (800.0f / dr);  // attack: about 1 ms
    else env *= decay;
    float e = env > TARGET / MAX_GAIN ? env : TARGET / MAX_GAIN;
    g = TARGET / e;
  }
  lastGain = g;
  float v = a * g;
  float av = fabsf(v);                              // soft limit above half scale
  if (av > 0.5f) v = (v > 0 ? 1 : -1) * (0.5f + 0.5f * tanhf((av - 0.5f) * 2));
  v = squelch(v);
  emit(v);
}

inline void in(float I, float Q) {
  if (cfg.flip) Q = -Q;
  float rit = ritHz;
  if (rit != 0) {                                   // RIT: x e^(-j 2pi rit t)
    if (rit != rotFor) {
      rotFor = rit;
      double w = -2 * M_PI * rit / IN_RATE;
      rotStepR = (float)cos(w); rotStepI = (float)sin(w);
    }
    float r = I * rotR - Q * rotI, q = I * rotI + Q * rotR;
    I = r; Q = q;
    float nr = rotR * rotStepR - rotI * rotStepI;
    rotI = rotR * rotStepI + rotI * rotStepR;
    rotR = nr;
    if (++rotN == 4096) {                           // keep the phasor on the unit circle
      rotN = 0;
      float g = 1.0f / sqrtf(rotR * rotR + rotI * rotI);
      rotR *= g; rotI *= g;
    }
  }
  if (nbOn) blank(I, Q);
  x1r[p1] = x1r[p1 + N1] = I;
  x1i[p1] = x1i[p1 + N1] = Q;
  if (++p1 == N1) p1 = 0;
  if (++ph < DECIM) return;
  ph = 0;
  const float *ar = x1r + p1, *ai = x1i + p1;       // oldest first (h1 is symmetric)
  float sr = dot(h1, ar, N1), si = dot(h1, ai, N1);
  if (dr != OUT_RATE) {                             // 16 -> 8 kHz (all but FM)
    xhr[pH] = xhr[pH + NH] = sr;
    xhi[pH] = xhi[pH + NH] = si;
    if (++pH == NH) pH = 0;
    if ((phh ^= 1)) return;
    sr = dot(hh, xhr + pH, NH);                     // (hh is symmetric)
    si = dot(hh, xhi + pH, NH);
  }
  for (int k = 0; k < NNOTCH; k++) {               // the manual notches
    float nh = notchHz[k];
    if (isnan(nh) || cfg.mode == M_FM || fabsf(nh) >= dr * 0.46f) continue;
    Notch& t = notches[k];
    if (nh != t.f || dr != t.dr) {
      t.f = nh; t.dr = dr;
      double w = 2 * M_PI * nh / dr;
      t.zR = (float)cos(w); t.zI = (float)sin(w);
      t.r = 1.0f - (float)M_PI * 80 / dr;           // 3 dB width about 80 Hz
      t.x1r = t.x1i = t.y1r = t.y1i = 0;
    }
    float yr = sr - (t.zR * t.x1r - t.zI * t.x1i) + t.r * (t.zR * t.y1r - t.zI * t.y1i);
    float yi = si - (t.zR * t.x1i + t.zI * t.x1r) + t.r * (t.zR * t.y1i + t.zI * t.y1r);
    t.x1r = sr; t.x1i = si; t.y1r = yr; t.y1i = yi;
    sr = yr; si = yi;
  }
  int n = n2;
  x2r[p2] = x2r[p2 + n] = sr;
  x2i[p2] = x2i[p2 + n] = si;
  if (++p2 >= n) p2 = 0;
  const float *br = x2r + p2, *bi = x2i + p2;
  float yr = dot(g2r, br, n) - dot(g2i, bi, n), yi = 0;
  if (cfg.mode != M_USB && cfg.mode != M_LSB) yi = dot(g2r, bi, n) + dot(g2i, br, n);   // (SSB hears the real part)
  demod(yr, yi);
}
}  // namespace dm
