// Band, mode and formatting helpers (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Helpers
// ============================================================================
int bandIndex(uint32_t f) {
  for (int i = 0; i < NBANDS; i++)
    if (f >= BANDS[i].lo && f <= BANDS[i].hi) return i;
  return -1;
}

const char* modeLabel(const char* m) {
  if (!strcmp(m, "PKTUSB")) return "DIGI";
  if (!strcmp(m, "PKTLSB")) return "DIGL";
  return m;
}

// the mode to show and to act on: jeSDR's own name when the console reports it,
// otherwise what Hamlib says (Hamlib reports FT8, FT4, RTTY, PSK... as USB)
const char* curMode() {
  if (jmode[0] && (DEMO_MODE || consoleOk)) return jmode;
  return modeLabel(rig.mode);
}

bool isJeOnlyMode(const char* m) {
  for (int i = FIRST_JE_MODE; i < (int)(sizeof(MODES) / sizeof(MODES[0])); i++)
    if (!strcmp(m, MODES[i])) return true;
  return false;
}

String stepLabel(uint32_t s) {
  if (s >= 1000000) return String(s / 1000000) + " MHz";
  if (s >= 1000)    return String(s / 1000) + " kHz";
  return String(s) + " Hz";
}

String stepShort(uint32_t s) {
  if (s >= 1000000) return String(s / 1000000) + "M";
  if (s >= 1000)    return String(s / 1000) + "k";
  return String(s);
}

String sUnits(int db) {
  if (db <= DB_MIN) return "S0";
  if (db <= 0) return "S" + String((db - DB_MIN) / 6);
  return "S9+" + String(db);
}

int dbToX(int db, int x0, int w) {
  db = constrain(db, DB_MIN, DB_MAX);
  return x0 + (long)(db - DB_MIN) * (w - 1) / (DB_MAX - DB_MIN);
}

uint16_t lerp565(uint16_t a, uint16_t b, float t) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return ((int)(ar + (br - ar) * t) << 11) | ((int)(ag + (bg - ag) * t) << 5) | (int)(ab + (bb - ab) * t);
}

void passbandHz(int& lo, int& hi) {
  int pb = rig.passband > 0 ? rig.passband : 2700;
  if (!strcmp(rig.mode, "USB") || !strncmp(rig.mode, "PKTUSB", 6) || !strcmp(rig.mode, "DIGU")) { lo = 0; hi = pb; }
  else if (!strcmp(rig.mode, "LSB") || !strncmp(rig.mode, "PKTLSB", 6) || !strcmp(rig.mode, "DIGL")) { lo = -pb; hi = 0; }
  else { lo = -pb / 2; hi = pb / 2; }
}
// the receive filter's edges from the dial: HPSDR adds the shift (dragged on the panadapter) ...
void filterEdgesHz(int& lo, int& hi) {
  passbandHz(lo, hi);
  if (hpsdrMode()) { lo += pbShift; hi += pbShift; }
}
// ... and where it listens: with RIT too
void rxPassbandHz(int& lo, int& hi) {
  filterEdgesHz(lo, hi);
  int r = ritNow();
  lo += r; hi += r;
}
