// hp_mod.h - the voice transmitter for radios that take raw IQ (HPSDR P1: the Hermes Lite 2).
// 16 kHz microphone audio in, 48 kHz IQ out, centered on the TX frequency (the dial).
//
//   USB / LSB: a 255-tap complex band-pass (the receiver's design, hp_demod.h) keeps one
//              sideband of the microphone: 200 Hz..width above the dial, or the mirror.
//   AM:        carrier at half scale plus the audio (low-passed), 80 % at most.
//   FM:        2.5 kHz deviation at full scale, audio low-passed to 3 kHz.
//   Then a limiter (instant attack, 0.3 s release) holds the IQ under 0.9 of full scale, and
//   interpolation by 3 (zero-stuffing and the receiver's 64-tap low-pass) makes 48 kHz.
//
// CW doesn't come through here: the HL2 shapes CW itself (its CWX mode, core/hpsdr.h).
// Plain C++ (no Arduino) so it can be tested off the board. One producer, one consumer.
#pragma once
#include "hp_demod.h"

namespace txm {
enum Mode { T_USB, T_LSB, T_AM, T_FM };
constexpr int N = dm::N2;                 // channel filter taps
constexpr int NP = 22;                    // taps per interpolation phase (3 x 22 = 66)
constexpr float CEIL = 0.9f;              // IQ ceiling (of full scale)

float *gr = nullptr, *gi;                 // channel filter, reversed for an oldest-first dot product
float *x;                                 // microphone delay line, written twice
float *zr, *zi;                           // 16 kHz IQ delay line for the interpolator, written twice
float hp3[3][NP];                         // the interpolation phases (x3 for the zero-stuffing)
int px = 0, pz = 0;
Mode mode = T_USB;
float micGain = 3.0f;
float lim = 1;                            // limiter gain
float fmPhase = 0, lastPeak = 0;

bool alloc() {
  if (gr) return true;
  float* b = (float*)calloc(2 * N + 2 * N + 4 * NP + N, sizeof(float));
  if (!b) return false;
  gi = b + N; x = gi + N; zr = x + 2 * N; zi = zr + 2 * NP;
  float* proto = zi + 2 * NP;
  (void)proto;
  gr = b;
  return true;
}

void design(Mode m, int width) {
  mode = m;
  double lo, hi;
  int w = width < 1500 ? 1500 : (width > 3000 ? 3000 : width);
  switch (m) {
    case T_USB: lo = 200;  hi = w; break;
    case T_LSB: lo = -w;   hi = -200; break;
    default:    lo = -3000; hi = 3000; break;   // AM / FM: a 3 kHz low-pass of the audio
  }
  static float p[N];
  dm::lowpass(p, N, (hi - lo) / 2 / dm::OUT_RATE, 6.0);
  double w0 = 2 * M_PI * (hi + lo) / 2 / dm::OUT_RATE;
  int mid = (N - 1) / 2;
  for (int j = 0; j < N; j++) {
    gr[j] = (float)(p[j] * cos(w0 * (j - mid)));
    gi[j] = (float)(-p[j] * sin(w0 * (j - mid)));
  }
  static float h[3 * NP];
  dm::lowpass(h, 3 * NP, 8000.0 / dm::IN_RATE, 8.0);
  for (int ph = 0; ph < 3; ph++)
    for (int k = 0; k < NP; k++) hp3[ph][k] = 3 * h[3 * k + ph];
  lim = 1;
  fmPhase = 0;
}

// one microphone sample (-1..1) in, three IQ samples out
inline void in(float m, float* I3, float* Q3) {
  m *= micGain;
  x[px] = x[px + N] = m;
  if (++px == N) px = 0;
  const float* a = x + px;                  // oldest first
  float yr = 0, yi = 0;
  for (int j = 0; j < N; j++) { yr += gr[j] * a[j]; yi += gi[j] * a[j]; }
  float I, Q;
  switch (mode) {
    case T_USB: case T_LSB: I = 2 * yr; Q = 2 * yi; break;   // one sideband: x2 for the half removed
    case T_AM: {
      float v = yr > 1 ? 1 : (yr < -1 ? -1 : yr);
      I = 0.5f * (1 + 0.8f * v); Q = 0;
      break;
    }
    case T_FM: default: {
      float v = yr > 1 ? 1 : (yr < -1 ? -1 : yr);
      fmPhase += (float)(2 * M_PI * 2500.0 / dm::OUT_RATE) * v;
      if (fmPhase > (float)M_PI) fmPhase -= (float)(2 * M_PI);
      else if (fmPhase < (float)-M_PI) fmPhase += (float)(2 * M_PI);
      I = 0.8f * cosf(fmPhase); Q = 0.8f * sinf(fmPhase);
      break;
    }
  }
  if (mode == T_USB || mode == T_LSB) {     // limiter: keeps the peaks under the ceiling
    float mag = sqrtf(I * I + Q * Q);
    if (mag * lim > CEIL) lim = CEIL / mag;
    else lim += (1 - lim) * 2e-4f;          // release: about 0.3 s
    I *= lim; Q *= lim;
    if (mag * lim > lastPeak) lastPeak = mag * lim;
  }
  zr[pz] = zr[pz + NP] = I;
  zi[pz] = zi[pz + NP] = Q;
  if (++pz == NP) pz = 0;
  const float *br = zr + pz, *bi = zi + pz;   // oldest first: phase taps reversed below
  for (int ph = 0; ph < 3; ph++) {
    float sr = 0, si = 0;
    for (int k = 0; k < NP; k++) { float h = hp3[ph][NP - 1 - k]; sr += h * br[k]; si += h * bi[k]; }
    if (sr > 1) sr = 1; else if (sr < -1) sr = -1;
    if (si > 1) si = 1; else if (si < -1) si = -1;
    I3[ph] = sr; Q3[ph] = si;
  }
}
}  // namespace txm
