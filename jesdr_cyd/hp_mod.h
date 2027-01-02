// hp_mod.h - the voice transmitter for radios that take raw IQ (HPSDR P1: the Hermes Lite 2).
// 16 kHz microphone audio in, 48 kHz IQ out, centered on the TX frequency (the dial).
//
//   First the speech processing, on the microphone's audio:
//   EQ:         three bands, -12..+12 dB each: a low shelf at 250 Hz, a peak at 1.2 kHz, a high
//               shelf at 2.5 kHz (RBJ biquads).
//   compressor: levels 1..10 level the speech (up to +15 dB, instant attack, 150 ms release); then,
//               for SSB, the sideband is driven up to 8 dB into an envelope clipper and filtered
//               again (an "RF clipper"): the average power rises while the peaks stay put.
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
float *cr, *ci;                           // the clipped sideband's delay line (the second filter)
int pc = 0;
float *zr, *zi;                           // 16 kHz IQ delay line for the interpolator, written twice
float hp3[3][NP];                         // the interpolation phases (x3 for the zero-stuffing)
int px = 0, pz = 0;
Mode mode = T_USB;
float micGain = 3.0f;
float lim = 1;                            // limiter gain
float fmPhase = 0, lastPeak = 0;
float monOut = 0;                         // the processed audio of the last sample (the TX monitor)

// ---- speech processing ----
struct Bq { float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  inline float run(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; } };
Bq eq[3];
int eqDb[3] = {99, 99, 99};               // what eq[] was designed for
int compLevel = 0;                        // 0 off .. 10
float compEnv = 0, compG = 1;

// RBJ cookbook: kind 0 low shelf, 1 peak (Q 1), 2 high shelf (S 1), at 16 kHz
void bqDesign(Bq& q, int kind, double f0, double dB) {
  double A = pow(10, dB / 40), w = 2 * M_PI * f0 / dm::OUT_RATE, cw = cos(w), sw = sin(w);
  double b0, b1, b2, a0, a1, a2;
  if (kind == 1) {
    double al = sw / 2;                     // Q = 1
    b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A;
  } else {
    double al = sw / 2 * sqrt(2), sa = 2 * sqrt(A) * al;   // S = 1
    if (kind == 0) {
      b0 = A * ((A + 1) - (A - 1) * cw + sa); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - sa);
      a0 = (A + 1) + (A - 1) * cw + sa; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - sa;
    } else {
      b0 = A * ((A + 1) + (A - 1) * cw + sa); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - sa);
      a0 = (A + 1) - (A - 1) * cw + sa; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - sa;
    }
  }
  q.b0 = (float)(b0 / a0); q.b1 = (float)(b1 / a0); q.b2 = (float)(b2 / a0); q.a1 = (float)(a1 / a0); q.a2 = (float)(a2 / a0);
  q.z1 = q.z2 = 0;
}
void setEq(int lo, int mid, int hi) {
  const int d[3] = {lo, mid, hi};
  static const double F[3] = {250, 1200, 2500};
  for (int k = 0; k < 3; k++)
    if (d[k] != eqDb[k]) { eqDb[k] = d[k]; bqDesign(eq[k], k, F[k], d[k]); }
}
inline float speech(float m) {
  for (int k = 0; k < 3; k++) if (eqDb[k]) m = eq[k].run(m);
  if (compLevel > 0) {
    float a = fabsf(m);
    compEnv = a > compEnv ? a : compEnv + (a - compEnv) * 4e-4f;   // instant attack, ~150 ms release
    float maxG = powf(10, compLevel * 1.5f / 20.0f);             // leveling: up to +15 dB at 10
    float want = compEnv > 1e-6f ? 0.5f / compEnv : maxG;
    want = want < 1 ? 1 : (want > maxG ? maxG : want);
    if (want < compG) compG = want;                              // down at once: no spike for the limiter
    else compG += (want - compG) * 0.002f;                       // up over ~30 ms
    m *= compG;
  }
  return m;
}

bool alloc() {
  if (gr) return true;
  float* b = (float*)calloc(2 * N + 2 * N + 4 * NP + N + 4 * N, sizeof(float));
  if (!b) return false;
  gi = b + N; x = gi + N; zr = x + 2 * N; zi = zr + 2 * NP;
  float* proto = zi + 2 * NP;
  cr = proto + N; ci = cr + 2 * N;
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
  compEnv = 0; compG = 1;
  memset(cr, 0, 2 * N * sizeof(float)); memset(ci, 0, 2 * N * sizeof(float)); pc = 0;
  for (auto& q : eq) q.z1 = q.z2 = 0;
}

// one microphone sample (-1..1) in, three IQ samples out
inline void in(float m, float* I3, float* Q3) {
  m = speech(m * micGain);
  monOut = m;
  x[px] = x[px + N] = m;
  if (++px == N) px = 0;
  const float* a = x + px;                  // oldest first
  float yr = 0, yi = 0;
  for (int j = 0; j < N; j++) { yr += gr[j] * a[j]; yi += gi[j] * a[j]; }
  float I, Q;
  switch (mode) {
    case T_USB: case T_LSB:
      I = 2 * yr; Q = 2 * yi;                // one sideband: x2 for the half removed
      if (compLevel > 0) {                   // the RF clipper, then the sideband filter again
        float d = powf(10, compLevel * 0.8f / 20.0f);
        I *= d; Q *= d;
        float mg = sqrtf(I * I + Q * Q);
        if (mg > CEIL) { I *= CEIL / mg; Q *= CEIL / mg; }
        cr[pc] = cr[pc + N] = I;
        ci[pc] = ci[pc + N] = Q;
        if (++pc == N) pc = 0;
        const float *ar = cr + pc, *ai = ci + pc;
        I = dm::dot(gr, ar, N) - dm::dot(gi, ai, N);
        Q = dm::dot(gr, ai, N) + dm::dot(gi, ar, N);
      }
      break;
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
