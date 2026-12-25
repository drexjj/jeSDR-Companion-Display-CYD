// Types used in function signatures live here so the Arduino IDE's
// auto-generated prototypes can see them.
#pragma once
#include <stdint.h>

enum RigResult { RIG_OK, RIG_ERR, RIG_TIMEOUT };

enum Target {
  T_NONE, T_BAND, T_MODE, T_FREQ, T_SCOPE, T_CTL, T_PAGE,
  T_TUNE_DN, T_FREQKEY, T_TUNE_UP, T_LOCK, T_SETUP,
  // adjust panel (order of the first four matters)
  T_P_DN, T_P_UP, T_P_TOGGLE, T_P_CLR, T_P_BAR, T_P_CLOSE, T_P_NONE,
  T_CLOCK,                        // the clock: opens Conditions
  T_PTT,                          // push to talk (boards with a microphone)
  T_BATT                          // the Tab5's battery badge: opens Power
};

enum Screen    { SCR_MAIN, SCR_SETUP, SCR_WIFI, SCR_KEYS, SCR_BAND, SCR_MODE, SCR_FREQ, SCR_CAL, SCR_DECODES, SCR_MACROS, SCR_HEARD,
                SCR_MEM, SCR_SPOTS, SCR_OTA, SCR_COND, SCR_POWER, SCR_LOG, SCR_LOGL };
enum KeyTarget { KT_PASS, KT_HOST, KT_SSID, KT_DXCALL, KT_RST, KT_MTEXT, KT_FTMACRO, KT_MEMNAME, KT_LOGF, KT_LOGQ, KT_MYCALL, KT_MYGRID };

// how an operator control talks to jeSDR
enum CtlKind {
  K_LEVEL,     // Hamlib level   (l/L NAME)       adjust panel
  K_FUNC,      // Hamlib function (u/U NAME)      tap toggles
  K_TCIFUNC,   // TCI on/off command               tap toggles
  K_AGC,       // Hamlib AGC level                 tap cycles
  K_FILTER,    // passband via Hamlib M            tap cycles presets
  K_SPLIT,     // Hamlib s/S                       tap toggles
  K_OFFSET,    // TCI rit_/xit_ offset + enable    adjust panel
  K_LOCAL,     // display-side toggle (CW decoder) tap toggles
  K_ACTION,    // opens a screen (FT8 decode list, macros)
  K_CONSOLE,   // jeSDR console setting (?NAME / NAME value)  adjust panel
  K_CYCLE,     // Hamlib level shown as 0..max steps (NR 0-10)  tap steps up, wrapping to OFF
  K_CONFLAG    // jeSDR console ON/OFF setting (?NAME / name ON|OFF)  tap toggles
};

struct Ctl {
  const char* label;
  CtlKind kind;
  const char* name;
  float minV, maxV, stepV;
  const char* unit;
  bool known;      // value has been read or set at least once
  bool isFloat;    // Hamlib float level (0..1) vs integer level
  float value;
  bool on;
  int offset;
};

struct Page { const char* name; int8_t ids[4]; };

// one FT8 / FT4 decode received from jeSDR over WSJT-X UDP
struct Ft8Decode {
  uint32_t ms;       // time of the period, ms since midnight UTC
  int16_t snr;
  int16_t dt10;      // time offset x10
  uint16_t df;       // audio offset, Hz
  char mode[4];      // "~" FT8, "+" FT4
  char msg[40];
  bool lowConf;
};

struct Rect { int16_t x, y, w, h; };

struct BpSeg { uint32_t lo, hi; uint8_t kind; };   // band-plan segment, Hz

struct Spot {                    // a station spotted by POTA, a DX cluster or the RBN
  uint32_t hz;                   // 0 = empty slot
  char call[12];
  uint8_t src;                   // SP_POTA, SP_CLUSTER, SP_RBN
  uint32_t ms;                   // millis() when last heard
  uint32_t life;                 // how long it stays, ms
  char mode[6];                  // "CW", "SSB", "FT8"... when the source says
  char info[12];                 // POTA park, RBN "24 dB"
  uint32_t txHz;                 // where the DX listens ("UP 2", "QSX 14025"), 0 = simplex
};

struct SolarData {               // hamqsl.com solar and band conditions
  bool ok;
  int sfi, ssn, a, k;
  char xray[8], noise[10], updated[28];
  uint8_t band[4][2];            // [80-40, 30-20, 17-15, 12-10][day, night]: 0 ?, 1 poor, 2 fair, 3 good
};

struct MemChan {                 // a memory channel; hz == 0 means empty
  uint32_t hz;
  char mode[8];
  char name[14];
};

struct HeardRx {                 // a station that received us (PSK Reporter) or a skimmer (RBN)
  char call[12];
  float lat, lon;                // NAN when unknown (RBN skimmers)
  int16_t snr;
  uint32_t hz;
  uint32_t ms;                   // millis() when stored
  char mode[6];
};

struct Layout {
  int16_t W, H;
  Rect band, mode, freq, clock;    // clock.w == 0: clock sits in the status line
  Rect ptt;                        // w == 0: no PTT button
  int16_t subY, subH;
  int16_t mtrY, mtrH, barW, readX;
  int16_t scoY, scoH, specH;       // scope area; top specH rows = spectrum, rest = waterfall
  int16_t ctlY, ctlH;              // operator control tiles
  int16_t tileY, tileH, tileW;     // navigation tiles (tileW is shared by both rows)
  bool portrait;
};
