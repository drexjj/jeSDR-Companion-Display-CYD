// hp_demod.h - the receiver for radios that send raw IQ (HPSDR P1: the Hermes Lite 2).
// jeSDR demodulates on the radio and sends audio; an HPSDR radio sends only IQ, so the display
// does what an SDR program would: 48 kHz IQ in, 16 kHz audio out to the speaker.
//
//   1. decimate: a 64-tap low-pass (+-8 kHz, about 80 dB down from 10 kHz) keeps every third
//      sample: 16 kHz complex, room for FM's +-5 kHz.
//   2. channel filter: a 255-tap complex band-pass (Kaiser window, about 240 Hz transition, 60 dB
//      stop band) picks the sideband and width: USB 100 Hz..width, LSB the mirror, CW / AM / FM
//      centered on the dial.
//   3. demodulate: SSB and DIGI take the real part; CW mixes the signal at the dial up to a
//      600 Hz tone (CWR down from it); AM takes the envelope; FM the phase step, de-emphasized.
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
constexpr int N1 = 64, N2 = 255;
constexpr float CW_PITCH = 600;
constexpr float TARGET = 0.2f;           // AGC output level (of full scale)
constexpr float MAX_GAIN = 1e5f;         // 100 dB: weaker than this, the noise stays below target
constexpr float NOISE_AT = 0.01f;        // AGC OFF: where the band noise sits (-40 dB)

struct Cfg {
  Mode mode = M_USB;
  int width = 2700;                      // Hz: SSB 100..width, others +-width/2
  int agc = A_MED;
  bool flip = false;                     // the "Flip IQ" setting: conjugate the input
  bool operator!=(const Cfg& o) const { return mode != o.mode || width != o.width || agc != o.agc || flip != o.flip; }
};

// about 10 KB, taken only when an HPSDR radio is in use (alloc())
float *h1, *g2r, *g2i;                   // channel filter, time-reversed for an oldest-first dot product
float *x1r, *x1i, *x2r, *x2i;            // delay lines, written twice so a window is contiguous
float* proto;                            // design scratch
bool alloc() {
  if (h1) return true;
  float* b = (float*)calloc(N1 + 2 * N2 + 4 * N1 + 4 * N2 + N2, sizeof(float));
  if (!b) return false;
  g2r = b + N1; g2i = g2r + N2;
  x1r = g2i + N2; x1i = x1r + 2 * N1; x2r = x1i + 2 * N1; x2i = x2r + 2 * N2; proto = x2i + 2 * N2;
  h1 = b;                                // last: another task may be checking h1
  return true;
}
int p1 = 0, p2 = 0, ph = 0;
Cfg cfg;
bool designed = false;
// demodulator state
float nco = 0, prevR = 1, prevI = 0, dc = 0, deemph = 0, env = 0;
constexpr int NB_BLK = 800, NB_N = 100;  // 50 ms blocks, 5 s of them
float blk[NB_N];                         // mean square of each block
int blkN = 0, blkFill = 0;
double blkSum = 0;
int blkCnt = 0;
float noise = 0;                         // band noise, RMS: the quietest block of the last 5 s
float testGain = 0;                      // tests only: a fixed gain, no limiter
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
  if (!designed) { lowpass(h1, N1, 8000.0 / IN_RATE, 8.0); designed = true; }
  double lo, hi;
  int w = c.width < 100 ? 100 : c.width;
  switch (c.mode) {
    case M_USB: lo = 100;  hi = w > 300 ? w : 300; break;
    case M_LSB: lo = -(w > 300 ? w : 300); hi = -100; break;
    default:    lo = -w / 2.0; hi = w / 2.0; break;
  }
  if (hi > 7000) hi = 7000;
  if (lo < -7000) lo = -7000;
  float* p = proto;
  lowpass(p, N2, (hi - lo) / 2 / OUT_RATE, 6.0);
  double w0 = 2 * M_PI * (hi + lo) / 2 / OUT_RATE;
  int m = (N2 - 1) / 2;
  for (int j = 0; j < N2; j++) {                    // h[k] = p[k] e^{+j w0 (k-m)}, read reversed
    g2r[j] = (float)(p[j] * cos(w0 * (j - m)));
    g2i[j] = (float)(-p[j] * sin(w0 * (j - m)));
  }
  double tau = c.agc == A_FAST ? 0.05 : (c.agc == A_SLOW ? 1.0 : 0.25);
  decay = (float)exp(-1.0 / (OUT_RATE * tau));
}

// one 16 kHz sample out of the channel filter
inline void demod(float yr, float yi) {
  float a;
  switch (cfg.mode) {
    case M_USB: case M_LSB: a = yr; break;
    case M_CW: case M_CWR: {
      nco += (cfg.mode == M_CW ? 1 : -1) * (float)(2 * M_PI * CW_PITCH / OUT_RATE);
      if (nco > (float)M_PI) nco -= (float)(2 * M_PI);
      else if (nco < (float)-M_PI) nco += (float)(2 * M_PI);
      a = yr * cosf(nco) - yi * sinf(nco);
      break;
    }
    case M_AM: {
      float m = sqrtf(yr * yr + yi * yi);
      dc += (m - dc) * 0.0005f;                     // the carrier: about 1.3 Hz
      a = m - dc;
      break;
    }
    case M_FM: default: {
      float d = atan2f(yi * prevR - yr * prevI, yr * prevR + yi * prevI);   // phase step
      prevR = yr; prevI = yi;
      deemph += (d - deemph) * 0.111f;              // 300 Hz de-emphasis
      float v = deemph * 0.7f;                      // ~3 kHz deviation at 1 kHz: about 0.25
      if (v > 1) v = 1; else if (v < -1) v = -1;
      if (out) out(v);
      return;
    }
  }
  float g, m = fabsf(a);
  blkSum += (double)a * a;
  if (++blkCnt == NB_BLK) {
    blk[blkN] = (float)(blkSum / NB_BLK);
    blkN = (blkN + 1) % NB_N;
    if (blkFill < NB_N) blkFill++;
    float mn = blk[0];
    for (int k = 1; k < blkFill; k++) if (blk[k] < mn) mn = blk[k];
    noise = sqrtf(mn);
    blkSum = 0; blkCnt = 0;
  }
  if (testGain > 0) { if (out) out(a * testGain); return; }
  if (cfg.agc == A_OFF) {
    float n = noise > NOISE_AT / MAX_GAIN ? noise : NOISE_AT / MAX_GAIN;
    g = NOISE_AT / n;
  } else {
    if (m > env) env += (m - env) * 0.05f;          // attack: about 1 ms
    else env *= decay;
    float e = env > TARGET / MAX_GAIN ? env : TARGET / MAX_GAIN;
    g = TARGET / e;
  }
  lastGain = g;
  float v = a * g;
  float av = fabsf(v);                              // soft limit above half scale
  if (av > 0.5f) v = (v > 0 ? 1 : -1) * (0.5f + 0.5f * tanhf((av - 0.5f) * 2));
  if (out) out(v);
}

inline void in(float I, float Q) {
  if (cfg.flip) Q = -Q;
  x1r[p1] = x1r[p1 + N1] = I;
  x1i[p1] = x1i[p1 + N1] = Q;
  if (++p1 == N1) p1 = 0;
  if (++ph < DECIM) return;
  ph = 0;
  float sr = 0, si = 0;
  const float *ar = x1r + p1, *ai = x1i + p1;       // oldest first (h1 is symmetric)
  for (int k = 0; k < N1; k++) { sr += h1[k] * ar[k]; si += h1[k] * ai[k]; }
  x2r[p2] = x2r[p2 + N2] = sr;
  x2i[p2] = x2i[p2 + N2] = si;
  if (++p2 == N2) p2 = 0;
  float yr = 0, yi = 0;
  const float *br = x2r + p2, *bi = x2i + p2;
  if (cfg.mode == M_USB || cfg.mode == M_LSB) {     // only the real part is heard
    for (int j = 0; j < N2; j++) yr += g2r[j] * br[j] - g2i[j] * bi[j];
  } else {
    for (int j = 0; j < N2; j++) {
      yr += g2r[j] * br[j] - g2i[j] * bi[j];
      yi += g2r[j] * bi[j] + g2i[j] * br[j];
    }
  }
  demod(yr, yi);
}
}  // namespace dm
