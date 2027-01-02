// Radio state and the operator-control table (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Radio model
// ============================================================================
struct Band { const char* name; uint32_t lo, hi, def; };
const Band BANDS[] = {
  {"80m",  3500000,  4000000,  3800000},
  {"60m",  5330500,  5406500,  5357000},
  {"40m",  7000000,  7300000,  7200000},
  {"30m", 10100000, 10150000, 10136000},
  {"20m", 14000000, 14350000, 14200000},
  {"17m", 18068000, 18168000, 18130000},
  {"15m", 21000000, 21450000, 21300000},
  {"12m", 24890000, 24990000, 24950000},
  {"10m", 28000000, 29700000, 28400000},
};
const int NBANDS = sizeof(BANDS) / sizeof(BANDS[0]);
uint32_t bandMem[NBANDS];

// jeSDR's mode names (console "mode <name>"); the last eight only exist in jeSDR
const char* MODES[] = {"USB", "LSB", "CW", "CWR", "AM", "FM", "DIGI",
                       "FT8", "FT4", "FT2", "RTTY", "PSK", "JTTY", "RADE", "JS8"};
const int FIRST_JE_MODE = 7;
const int NMODES = sizeof(MODES) / sizeof(MODES[0]);

const uint32_t STEPS[] = {10, 100, 1000, 10000, 100000};
const int NSTEPS = sizeof(STEPS) / sizeof(STEPS[0]);

const int DB_MIN = -54, DB_MAX = 40;   // Hamlib STRENGTH: dB rel. S9
const int BAR_X = 4;

struct RigState {
  volatile uint32_t freq = 7074000;
  char mode[10] = "USB";
  int passband = 2700;
  int strength = DB_MIN;
  bool strengthOk = false;
  bool ptt = false;            // radio's own TX state (read only)
  float watts = -1;
  float swr = -1;
  volatile bool online = false;
} rig;

uint32_t tuneStep = 1000;
bool locked = false;
Screen screen = SCR_MAIN;

// {CALL} and {RST} for macros, shared by the macros screen and the keyboard
String dxCall, dxRst = "599";
bool ftEdit = false;              // FT macro edit mode on the macros screen
int ftEditIdx = 0;                // FT macro being edited on the keyboard

// jeSDR console state (written by the console task on core 0)
volatile bool consoleOk = false;       // the last console session worked
char jmode[10] = "";                   // jeSDR's own mode, from "?MODE"
volatile bool jmodeChanged = false;
volatile bool feedRegistered = false;  // this display is in jeSDR's WSJTX_UDP list
volatile bool feedTried = false;

// signal history (fallback scope view)
const int HIST = HAL_MAXW;          // one column per pixel of the widest layout
int8_t hist[HIST];
bool histTx[HIST];
int histHead = 0;
int peakDb = DB_MIN;
uint32_t peakAt = 0;

bool dHeader = true, dSub = true, dMeter = true, dScope = true, dTiles = true;
bool dCtl = true, dPanel = false, scopeRepaint = false;
uint32_t conFlagAt = 0;          // when CESSB (a console ON/OFF setting) was last switched here

// ============================================================================
// Operator controls: data
// ============================================================================
enum CtlId { C_VOL, C_IFG, C_AGC, C_FILTER, C_NR, C_NB, C_NOTCH, C_SQL, C_DRIVE,
             C_MIC, C_COMP, C_MON, C_SPLIT, C_RIT, C_XIT, C_WPM, C_CWDEC, C_FT8, C_MACRO, C_ZERO, C_HEARD,
             C_MEM, C_SPOTS, C_CESSB, C_LOG, C_COND, C_AB, C_TUNE, C_REC, C_COUNT };

Ctl CTL[C_COUNT] = {
  //  label     kind       name             min    max    step   unit
  {"VOL",     K_LEVEL,   "AF",            0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"IF GAIN", K_CONSOLE, "IF",            0,     100,   5,     "", false, false, 0, false, 0},
  {"AGC",     K_AGC,     "AGC",           0,     0,     0,     "", false, false, 0, false, 0},
  {"FILTER",  K_FILTER,  "",              0,     0,     0,     "", false, false, 0, false, 0},
  {"NR",      K_CYCLE,   "NR",            0,     10,    1,     "", false, false, 0, false, 0},
  {"NB",      K_FUNC,    "NB",            0,     0,     0,     "", false, false, 0, false, 0},
  {"NOTCH",   K_TCIFUNC, "rx_anf_enable", 0,     0,     0,     "", false, false, 0, false, 0},
  {"SQL",     K_LEVEL,   "SQL",           0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"DRIVE",   K_LEVEL,   "RFPOWER",       0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"MIC",     K_LEVEL,   "MICGAIN",       0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"COMP",    K_CYCLE,   "COMP",          0,     10,    1,     "", false, false, 0, false, 0},   // 0 (OFF) to 10
  {"MON",     K_CYCLE,   "MONITOR_GAIN",  0,     10,    1,     "", false, false, 0, false, 0},   // TX monitor, 0 (OFF) to 10
  {"SPLIT",   K_SPLIT,   "",              0,     0,     0,     "", false, false, 0, false, 0},
  {"RIT",     K_OFFSET,  "rit",           -2000, 2000,  10,    " Hz", false, false, 0, false, 0},
  {"XIT",     K_OFFSET,  "xit",           -2000, 2000,  10,    " Hz", false, false, 0, false, 0},
  {"WPM",     K_LEVEL,   "KEYSPD",        5,     50,    1,     " wpm", false, false, 0, false, 0},
  {"CW DEC",  K_LOCAL,   "",              0,     0,     0,     "",     false, false, 0, false, 0},
#if defined(UI_TAB5)
  {"FTx DECODES", K_ACTION, "",            0,     0,     0,     "",     false, false, 0, false, 0},   // FT8, FT4, FT2
#else
  {"FTx",     K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
#endif
  {"MACRO",   K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"ZERO",    K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"HEARD",   K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"MEMORY",  K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"SPOTS",   K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"CESSB",   K_CONFLAG, "CESSB",         0,     0,     0,     "",     false, false, 0, false, 0},
  {"LOG",     K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"CONDITIONS", K_ACTION, "",             0,     0,     0,     "",     false, false, 0, false, 0},
  {"VFO A/B", K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},   // HPSDR: swap A and B
  {"TUNE",    K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},   // HPSDR: a carrier at TUNE power
  {"RECORDER", K_ACTION, "",              0,     0,     0,     "",     false, false, 0, false, 0},   // HPSDR: QSO and message recorder
};

// control pages; the CW set is used in CW / CWR
// control pages: one set for voice/AM/FM, one for CW, one for digital modes
const Page PAGES_STD[] = {
  {"RX",  {C_VOL, C_IFG, C_AGC, C_FILTER}},
  {"DSP", {C_NR, C_NB, C_NOTCH, C_SQL}},
  {"TX",  {C_DRIVE, C_MIC, C_COMP, C_CESSB}},
  {"VFO", {C_SPLIT, C_RIT, C_XIT, C_MON}},
  {"MORE", {C_MEM, C_SPOTS, C_LOG, C_MACRO}},
};
const Page PAGES_CW[] = {
  {"RX",  {C_MACRO, C_VOL, C_IFG, C_FILTER}},
  {"CW",  {C_CWDEC, C_ZERO, C_WPM, C_RIT}},
  {"DSP", {C_NR, C_NB, C_NOTCH, C_AGC}},
  {"TX",  {C_DRIVE, C_MON, C_XIT, C_SPLIT}},
  {"MORE", {C_MEM, C_SPOTS, C_HEARD, C_LOG}},
};
const Page PAGES_DIG[] = {
  {"RX",  {C_FT8, C_VOL, C_IFG, C_FILTER}},          // MACRO is on the MORE page
  {"DSP", {C_NR, C_NB, C_NOTCH, C_SQL}},
  {"TX",  {C_HEARD, C_DRIVE, C_COMP, C_MON}},
  {"VFO", {C_SPLIT, C_RIT, C_XIT, C_AGC}},
  {"MORE", {C_MEM, C_SPOTS, C_LOG, C_MACRO}},
};
#if defined(UI_TAB5)
// FT8 / FT4 / FT2 on the Tab5: only what matters there (the decodes are on the screen itself)
const Page PAGES_FTX[] = {
  {"RX",  {C_VOL, C_IFG, C_AGC, C_NR}},
  {"TX",  {C_DRIVE, C_COMP, C_MON, C_HEARD}},
  {"MORE", {C_MEM, C_SPOTS, C_LOG, C_MACRO}},
};
#endif
const int NPAGES = 5;
int pageIdx = 0;
int hitIdx = 0;
int panelCtl = -1;               // control shown in the adjust panel, -1 = closed
uint32_t panelTouched = 0;
String rigLevels, rigFuncs;      // what jeSDR's rigctld says it can set
bool capsKnown = false, capsPending = true;
volatile bool ctlTciDirty = false;
WiFiUDP udp;                     // WSJT-X UDP listener for FT8 / FT4 decodes
WebServer web(80);               // live screenshots
bool webStarted = false;
bool udpStarted = false;

// forward declarations
extern volatile int conIfPending;
extern volatile uint32_t conIfAt;
void passbandHz(int& lo, int& hi);
void showMacros();
String macroSetName(bool longForm);
void cwTrack();
void showDecodes();
void discoverCaps();
void pollNextCtl();
bool wfMode();
