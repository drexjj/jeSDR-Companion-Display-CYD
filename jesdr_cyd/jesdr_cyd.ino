/*
  jeSDR companion dashboard
  for ESP32 touch display boards, from 2.4" "Cheap Yellow Displays" to the 7" CrowPanel and
  the M5Stack Tab5. The board is chosen in config.h / platformio.ini; pins and drivers for
  each one are in boards.h, the display and touch layer in display_hal.h.

  Main screen, after jeSDR's own:
    header ........ BAND, MODE, frequency (tap a digit = tuning step)
    status line ... step, filter width, lock, link state, UTC + local clock
    S-meter ....... S-units / dBm on receive, power / SWR on transmit
    scope ......... live spectrum + waterfall from jeSDR's TCI IQ stream (tap to tune),
                    or a signal-strength history when TCI is off
    control row ... paged operator controls (RX / DSP / TX / VFO, CW page in CW modes):
                    VOL, IF GAIN, AGC, FILTER, NR, NB, NOTCH, SQL, DRIVE, MIC, COMP,
                    MON, SPLIT, RIT, XIT, WPM. Levels open an adjust panel.
    nav row ....... TUNE -, FREQ (keypad entry), TUNE +, LOCK, SETUP
    web page ...... http://<display-ip>/ : screenshot on request + all SETUP options;
                    screenshots also over USB (tools/jesdr_screen.py)
    macros ........ full-screen macros for CW, RTTY/PSK/JTTY, FT8/FT4/FT2 and the
                    voice keyer (MACRO tile), with STOP and free text
    decoders ...... FT8 / FT4 list from jeSDR's WSJT-X UDP feed (FT8 tile); tap a
                    decode, then ANSWER, to call that station
                    CW decoder on the display itself from the TCI IQ stream (CW DEC tile)
    BAND / MODE ... open picker sheets

  SETUP screen: Wi-Fi network (scan + on-screen keyboard), radio IP, screen rotation,
  touch calibration, colors, waterfall on/off, span, IQ flip, reset. Settings are kept
  in flash (NVS).

  Links to the radio:
    Hamlib rigctld (TCP 4532)  frequency, S-meter, power, SWR, TX state, control
    jeSDR console  (TCP 8081)  jeSDR's own modes (FT8, FT4, FT2, RTTY, PSK...) and
                               registering this display for the FT8 decode feed
    TCI (WebSocket, TCP 50001) IQ samples for the waterfall, handled on CPU core 0

  Libraries: LovyanGFX (lovyan03), XPT2046_Touchscreen (Paul Stoffregen). Nothing else.
  Arduino core for ESP32 3.x (the M5Stack Tab5 needs it).
  At power-up, while the splash shows: tap = reset rotation and open SETUP,
  hold 3 s = touch calibration.
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <HTTPUpdate.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <nvs.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include <SPI.h>
#include <Preferences.h>
#include <math.h>
#include <time.h>
#include "config.h"
#include "display_hal.h"
#include "dash_types.h"
#include "shot_page.h"
#include "world_map.h"
#if HAL_KIND == HAL_TAB5
#include <ESP_HostedOTA.h>
#endif

// ============================================================================
// Hardware
// ============================================================================
// display, touch and LED drivers for each board: display_hal.h / boards.h
lgfx::LGFX_Sprite sprFreq(&tft);
lgfx::LGFX_Sprite sprMeter(&tft);
lgfx::LGFX_Sprite sprScope(&tft);
Preferences prefs;

// ============================================================================
// Colors (RGB565)
// ============================================================================
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
// The theme colors are variables: SETUP > Night theme swaps in a red set that keeps night vision.
uint16_t C_BG      = rgb(11, 15, 20);
uint16_t C_PANEL   = rgb(22, 29, 38);
uint16_t C_EDGE    = rgb(44, 56, 70);
uint16_t C_GRID    = rgb(30, 40, 52);
uint16_t C_TEXT    = rgb(230, 237, 243);
uint16_t C_DIM     = rgb(125, 138, 153);
uint16_t C_ACCENT  = rgb(79, 195, 247);
uint16_t C_GREEN   = rgb(63, 185, 80);
uint16_t C_AMBER   = rgb(240, 180, 41);
uint16_t C_RED     = rgb(248, 81, 73);
uint16_t C_TXBG    = rgb(90, 20, 20);
uint16_t C_PASS    = rgb(20, 44, 66);
uint16_t C_SPECFIL = rgb(16, 52, 76);
uint16_t C_KEY     = rgb(30, 39, 50);
bool nightTheme = false;

void applyTheme(bool night) {
  nightTheme = night;
  struct { uint16_t* c; uint16_t day, night; } T[] = {
    {&C_BG,      rgb(11, 15, 20),    rgb(10, 2, 2)},
    {&C_PANEL,   rgb(22, 29, 38),    rgb(28, 6, 5)},
    {&C_EDGE,    rgb(44, 56, 70),    rgb(74, 18, 12)},
    {&C_GRID,    rgb(30, 40, 52),    rgb(42, 10, 8)},
    {&C_TEXT,    rgb(230, 237, 243), rgb(255, 112, 80)},
    {&C_DIM,     rgb(125, 138, 153), rgb(150, 52, 38)},
    {&C_ACCENT,  rgb(79, 195, 247),  rgb(255, 84, 44)},
    {&C_GREEN,   rgb(63, 185, 80),   rgb(214, 124, 32)},
    {&C_AMBER,   rgb(240, 180, 41),  rgb(255, 160, 44)},
    {&C_RED,     rgb(248, 81, 73),   rgb(255, 36, 28)},
    {&C_TXBG,    rgb(90, 20, 20),    rgb(92, 10, 4)},
    {&C_PASS,    rgb(20, 44, 66),    rgb(52, 12, 8)},
    {&C_SPECFIL, rgb(16, 52, 76),    rgb(62, 14, 8)},
    {&C_KEY,     rgb(30, 39, 50),    rgb(36, 8, 6)},
  };
  for (auto& t : T) *t.c = night ? t.night : t.day;
}

// A fixed color as the current theme shows it: unchanged by day, a red of the same brightness
// at night (band plan, spot labels and other colors that aren't theme colors).
uint16_t th(uint16_t c) {
  if (!nightTheme) return c;
  int r = (c >> 8) & 0xF8, g = (c >> 3) & 0xFC, b = (c << 3) & 0xF8;
  int lum = (r * 77 + g * 150 + b * 29) >> 8;
  return rgb(lum, lum * 3 / 10, lum * 3 / 20);
}

// ============================================================================
// Settings (NVS)
// ============================================================================
const uint32_t SPANS[] = {48000, 24000, 12000, 6000};
const int NSPANS = sizeof(SPANS) / sizeof(SPANS[0]);
const uint8_t ROT_ORDER[] = {1, 3, 0, 2};
// default FT macros (free text, sent with "ft8 text"); editable on the display and the web page
const char* FTM_DEFAULT[4] = {"TNX|TNX 73 GL", "QRZ|QRZ {MYCALL}", "QRT|QRT 73", "TEST|TEST {MYCALL}"};
const char* rotName(uint8_t r) {
  switch (r) { case 0: return "Portrait"; case 2: return "Portrait flip"; case 3: return "Landscape flip"; default: return "Landscape"; }
}

struct Settings {
  String ssid, pass, host;
  uint8_t rot = 1;
  bool wf = true;
  uint8_t spanIdx = 1;
  bool inv = false;
  bool invert = false;      // display color inversion
  bool swapRB = false;      // swap red and blue (panels shipped with either color order)
  bool calValid = false;    // touch calibration present
  uint8_t peakIdx = 2;      // spectrum peak hold: index into PEAK_S
  uint8_t wfBlk = 2;        // waterfall black level: index into WF_BLACK
  uint8_t wfCon = 1;        // waterfall contrast: index into WF_CONTRAST
  uint8_t bandPlan = 1;     // band-plan strip: 0 off, 1 auto (from grid), 2..4 = IARU region 1..3
  bool miles = false;       // FT8 list distances in miles
  bool pota = true;         // POTA activator spots on the spectrum
  uint8_t cluster = 0;      // spot cluster: index into CLUSTER_NAME (0 = off)
  String clusterHost;       // "host:port" for the Custom cluster
  uint8_t swrMax = 3;       // SWR guard: index into SWR_LIMIT (0 = off)
  bool bandGuard = true;    // refuse to transmit outside the band plan
  uint8_t bright = 0;       // backlight: index into BRIGHT_PCT
  uint8_t dim = 0;          // dim after: index into DIM_MIN (0 = never)
  bool night = false;       // red night theme
  bool solar = true;        // solar and band conditions from hamqsl.com
  bool knob = false;        // tuning knob (rotary encoder) on
  int8_t knA = KNOB_A, knB = KNOB_B, knSw = KNOB_SW;   // its pins (-1 = none)
  uint8_t knDiv = 0;        // encoder steps per click: index into KNOB_DIV
  bool knRev = false;       // turn the other way
  bool audio = false;       // radio audio both ways over jeSDR's web interface (Tab5)
  uint8_t vol = 5;          // speaker volume, 0..10
  String webPass;           // jeSDR's web password (WEBPASS), if it asks for one
  String ftm[4];            // FT8/FT4/FT2 macros, "LABEL|text"
  float cal[6];             // raw -> landscape: lx = c0*rx + c1*ry + c2, ly = c3*rx + c4*ry + c5
} S;

// defined further down, used earlier
extern char guardMsg[40];
extern uint32_t guardAt;
extern volatile int heardN;
extern volatile bool heardWant, heardDirty;
extern uint32_t heardAt;
extern volatile uint32_t spotGen;
extern volatile int otaState;
const uint8_t BRIGHT_PCT[] = {100, 75, 50, 25};
const uint8_t DIM_MIN[] = {0, 1, 2, 5, 10, 30};
extern volatile bool solarWant, solarDirty;
extern uint32_t splitTxHz;
extern volatile float supplyV, supplyA;
extern volatile bool supplyOk, supplyDirty;
bool webAudioUp();
bool webAudioPlaying();
bool webAudioKeyed();
const char* webAudioStatus();
void webAudioPtt(bool on);
void webAudioBegin();
bool webAudioPoll();
extern bool splitFromSpot;
uint32_t solarAt = 0, solarRetry = 0;          // last hamqsl.com fetch; next retry after a failure
volatile bool otaCheckReq = false, otaInstallReq = false, otaDirty = false;
bool tlsBegin(const char* who);
void tlsEnd();
enum { OTA_IDLE, OTA_CHECKING, OTA_CURRENT, OTA_AVAIL, OTA_FAIL, OTA_RUNNING };
extern MemChan mem[];
extern int memEditIdx;
#define PSKR_MIN_GAP 300000UL                 // PSK Reporter asks for at most one query per 5 minutes
const float SWR_LIMIT[] = {0, 2.0f, 2.5f, 3.0f};   // SWR guard settings (0 = off)

void loadSettings() {
  prefs.begin("jesdr", true);
  S.ssid    = prefs.getString("ssid", WIFI_SSID);
  S.pass    = prefs.getString("pass", WIFI_PASS);
  S.host    = prefs.getString("host", RIG_HOST);
  S.rot     = prefs.getUChar("rot", DEFAULT_ROTATION);
  S.wf      = prefs.getBool("wf", true);
  S.spanIdx = prefs.getUChar("span", 1);
  S.inv     = prefs.getBool("inv", false);
  S.invert  = prefs.getBool("invert", DEFAULT_INVERT);
  S.swapRB  = prefs.getBool("swaprb", false);
  S.peakIdx  = prefs.getUChar("peak", 2);
  S.wfBlk    = prefs.getUChar("wfblk", 2);
  S.wfCon    = prefs.getUChar("wfcon", 1);
  S.bandPlan = prefs.getUChar("bplan", 1);
  S.miles    = prefs.getBool("miles", false);
  S.pota     = prefs.getBool("pota", true);
  S.cluster  = prefs.getUChar("cluster", 0);
  S.clusterHost = prefs.getString("chost", "dxc.nc7j.com:7373");
  S.swrMax   = prefs.getUChar("swrmax", 3);
  S.bandGuard = prefs.getBool("bguard", true);
  S.bright    = min((int)prefs.getUChar("bright", 0), 3);
  S.dim       = min((int)prefs.getUChar("dim", 0), 5);
  S.night     = prefs.getBool("night", false);
  S.solar     = prefs.getBool("solar", true);
  S.knob      = prefs.getBool("knob", false);
  S.knA       = prefs.getChar("knA", KNOB_A);
  S.knB       = prefs.getChar("knB", KNOB_B);
  S.knSw      = prefs.getChar("knS", KNOB_SW);
  S.knDiv     = min((int)prefs.getUChar("knDiv", 0), 2);
  S.knRev     = prefs.getBool("knRev", false);
  S.audio     = prefs.getBool("audio", false);
  S.vol       = min((int)prefs.getUChar("vol", 5), 10);
  S.webPass   = prefs.getString("wpass", "");
  S.calValid = prefs.getBytes("cal", S.cal, sizeof(S.cal)) == sizeof(S.cal);
  for (int i = 0; i < 4; i++) {
    char k[6];
    snprintf(k, sizeof k, "ftm%d", i + 1);
    S.ftm[i] = prefs.getString(k, FTM_DEFAULT[i]);
  }
  prefs.end();
  if (S.rot > 3) S.rot = 1;
  if (S.spanIdx >= NSPANS) S.spanIdx = 1;
  if (S.peakIdx > 4) S.peakIdx = 2;
  if (S.wfBlk > 5) S.wfBlk = 2;
  if (S.wfCon > 3) S.wfCon = 1;
  if (S.bandPlan > 4) S.bandPlan = 1;
  if (S.cluster > 4) S.cluster = 0;
  if (S.swrMax > 3) S.swrMax = 3;
}

void saveSettings() {
  prefs.begin("jesdr", false);
  prefs.putString("ssid", S.ssid);
  prefs.putString("pass", S.pass);
  prefs.putString("host", S.host);
  prefs.putUChar("rot", S.rot);
  prefs.putBool("wf", S.wf);
  prefs.putUChar("span", S.spanIdx);
  prefs.putBool("inv", S.inv);
  prefs.putBool("invert", S.invert);
  prefs.putBool("swaprb", S.swapRB);
  prefs.putUChar("peak", S.peakIdx);
  prefs.putUChar("wfblk", S.wfBlk);
  prefs.putUChar("wfcon", S.wfCon);
  prefs.putUChar("bplan", S.bandPlan);
  prefs.putBool("miles", S.miles);
  prefs.putBool("pota", S.pota);
  prefs.putUChar("cluster", S.cluster);
  prefs.putString("chost", S.clusterHost);
  prefs.putUChar("swrmax", S.swrMax);
  prefs.putBool("bguard", S.bandGuard);
  prefs.putUChar("bright", S.bright);
  prefs.putUChar("dim", S.dim);
  prefs.putBool("night", S.night);
  prefs.putBool("solar", S.solar);
  prefs.putBool("knob", S.knob);
  prefs.putChar("knA", S.knA);
  prefs.putChar("knB", S.knB);
  prefs.putChar("knS", S.knSw);
  prefs.putUChar("knDiv", S.knDiv);
  prefs.putBool("knRev", S.knRev);
  prefs.putBool("audio", S.audio);
  prefs.putUChar("vol", S.vol);
  prefs.putString("wpass", S.webPass);
  for (int i = 0; i < 4; i++) {
    char k[6];
    snprintf(k, sizeof k, "ftm%d", i + 1);
    prefs.putString(k, S.ftm[i]);
  }
  prefs.end();
}

void saveCal() {
  prefs.begin("jesdr", false);
  if (S.calValid) prefs.putBytes("cal", S.cal, sizeof(S.cal));
  else prefs.remove("cal");
  prefs.end();
}

bool wifiConfigured() { return S.ssid.length() > 0 && S.ssid != "your-wifi-ssid"; }

// ============================================================================
// Layout (computed per rotation)
// ============================================================================
Layout L;

// The fixed-height rows (header, status line, meter, control and navigation tiles) keep
// their size on every screen; extra width widens them and extra height goes to the
// spectrum and waterfall. 320x240 / 240x320 give exactly the original layout.
void computeLayout(uint8_t rot) {
  int16_t W = tft.width(), H = tft.height();
  L.W = W; L.H = H;
  L.portrait = H > W;
  L.tileW = (W - 10) / 5;
  if (!L.portrait) {
    L.band  = {2, 2, 50, 34};
    L.mode  = {56, 2, 54, 34};
    L.freq  = {112, 0, (int16_t)(W - 112), 38};
    L.clock = {0, 0, 0, 0};
    L.subY = 38;  L.subH = 16;
    L.mtrY = 55;  L.mtrH = 26; L.barW = W - 94; L.readX = W - 82;
    L.tileH = 34; L.tileY = H - 36;
    L.ctlH = 34;  L.ctlY = L.tileY - 37;
    L.scoY = 83;  L.scoH = L.ctlY - 2 - L.scoY;
    L.specH = max(26, L.scoH * 32 / 100);
    L.ptt = {0, 0, 0, 0};
#if defined(HAL_AUDIO_TAB5)
    if (S.audio) { L.ptt = {114, 2, 80, 34}; L.freq.x = 198; L.freq.w = W - 198; }
#endif
  } else {
    L.band  = {2, 2, 56, 34};
    L.mode  = {62, 2, 58, 34};
    L.clock = {124, 2, (int16_t)(W - 126), 34};
    L.freq  = {2, 38, (int16_t)(W - 4), 38};
    L.subY = 77;  L.subH = 16;
    L.mtrY = 95;  L.mtrH = 26; L.barW = W - 94; L.readX = W - 84;
    L.tileH = 35; L.tileY = H - 37;
    L.ctlH = 35;  L.ctlY = L.tileY - 38;
    L.scoY = 123; L.scoH = L.ctlY - 2 - L.scoY;
    L.specH = max(34, L.scoH * 28 / 100);
    L.ptt = {0, 0, 0, 0};
#if defined(HAL_AUDIO_TAB5)
    if (S.audio) { L.ptt = {(int16_t)(W - 82), 2, 80, 34}; L.clock.w = W - 126 - 84; }
#endif
  }
  (void)rot;
}

void allocSprites() {
  sprFreq.deleteSprite();
  sprMeter.deleteSprite();
  sprScope.deleteSprite();
  sprFreq.setColorDepth(16);
  sprMeter.setColorDepth(16);
  sprScope.setColorDepth(16);
  sprFreq.setPsram(halSpritePsram());
  sprMeter.setPsram(halSpritePsram());
  sprScope.setPsram(halSpritePsram());
  // Boards without PSRAM draw the frequency and the meter straight onto the screen: the
  // 32 KB those two sprites would take is what Wi-Fi and the network need to keep working.
  if (!lowMem()) {
    if (!sprFreq.createSprite(L.freq.w, L.freq.h)) Serial.println("freq sprite alloc failed");
    if (!sprMeter.createSprite(L.W, L.mtrH))       Serial.println("meter sprite alloc failed");
  }
  if (!sprScope.createSprite(L.W, L.scoH))       Serial.println("scope sprite alloc failed");
  memReport("screen buffers");
}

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

// ============================================================================
// Operator controls: data
// ============================================================================
enum CtlId { C_VOL, C_IFG, C_AGC, C_FILTER, C_NR, C_NB, C_NOTCH, C_SQL, C_DRIVE,
             C_MIC, C_COMP, C_MON, C_SPLIT, C_RIT, C_XIT, C_WPM, C_CWDEC, C_FT8, C_MACRO, C_ZERO, C_HEARD,
             C_MEM, C_SPOTS, C_COUNT };

Ctl CTL[C_COUNT] = {
  //  label     kind       name             min    max    step   unit
  {"VOL",     K_LEVEL,   "AF",            0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"IF GAIN", K_CONSOLE, "IF",            0,     100,   5,     "", false, false, 0, false, 0},
  {"AGC",     K_AGC,     "AGC",           0,     0,     0,     "", false, false, 0, false, 0},
  {"FILTER",  K_FILTER,  "",              0,     0,     0,     "", false, false, 0, false, 0},
  {"NR",      K_FUNC,    "NR",            0,     0,     0,     "", false, false, 0, false, 0},
  {"NB",      K_FUNC,    "NB",            0,     0,     0,     "", false, false, 0, false, 0},
  {"NOTCH",   K_TCIFUNC, "rx_anf_enable", 0,     0,     0,     "", false, false, 0, false, 0},
  {"SQL",     K_LEVEL,   "SQL",           0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"DRIVE",   K_LEVEL,   "RFPOWER",       0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"MIC",     K_LEVEL,   "MICGAIN",       0,     1,     0.05f, "%", false, false, 0, false, 0},
  {"COMP",    K_FUNC,    "COMP",          0,     0,     0,     "", false, false, 0, false, 0},
  {"MON",     K_FUNC,    "MON",           0,     0,     0,     "", false, false, 0, false, 0},
  {"SPLIT",   K_SPLIT,   "",              0,     0,     0,     "", false, false, 0, false, 0},
  {"RIT",     K_OFFSET,  "rit",           -2000, 2000,  10,    " Hz", false, false, 0, false, 0},
  {"XIT",     K_OFFSET,  "xit",           -2000, 2000,  10,    " Hz", false, false, 0, false, 0},
  {"WPM",     K_LEVEL,   "KEYSPD",        5,     50,    1,     " wpm", false, false, 0, false, 0},
  {"CW DEC",  K_LOCAL,   "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"FT8",     K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"MACRO",   K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"ZERO",    K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"HEARD",   K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"MEMORY",  K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
  {"SPOTS",   K_ACTION,  "",              0,     0,     0,     "",     false, false, 0, false, 0},
};

// control pages; the CW set is used in CW / CWR
// control pages: one set for voice/AM/FM, one for CW, one for digital modes
const Page PAGES_STD[] = {
  {"RX",  {C_VOL, C_IFG, C_AGC, C_FILTER}},
  {"DSP", {C_NR, C_NB, C_NOTCH, C_SQL}},
  {"TX",  {C_MACRO, C_DRIVE, C_MIC, C_COMP}},
  {"VFO", {C_SPLIT, C_RIT, C_XIT, C_MON}},
  {"MORE", {C_MEM, C_SPOTS, C_HEARD, C_FT8}},
};
const Page PAGES_CW[] = {
  {"RX",  {C_MACRO, C_VOL, C_IFG, C_FILTER}},
  {"CW",  {C_CWDEC, C_ZERO, C_WPM, C_RIT}},
  {"DSP", {C_NR, C_NB, C_NOTCH, C_AGC}},
  {"TX",  {C_DRIVE, C_MON, C_XIT, C_SPLIT}},
  {"MORE", {C_MEM, C_SPOTS, C_HEARD, C_FT8}},
};
const Page PAGES_DIG[] = {
  {"RX",  {C_FT8, C_MACRO, C_VOL, C_IFG}},
  {"DSP", {C_NR, C_NB, C_NOTCH, C_SQL}},
  {"TX",  {C_HEARD, C_DRIVE, C_COMP, C_MON}},
  {"VFO", {C_SPLIT, C_RIT, C_XIT, C_AGC}},
  {"MORE", {C_MEM, C_SPOTS, C_HEARD, C_MACRO}},
};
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

// waterfall color ramp: black -> dark blue -> cyan -> yellow -> red
uint16_t heat(float t) {
  t = constrain(t, 0.0f, 1.0f);
  uint16_t c0 = rgb(4, 8, 20), c1 = rgb(16, 50, 110), c2 = rgb(40, 180, 230), c3 = rgb(245, 215, 60), c4 = rgb(250, 60, 50);
  if (nightTheme) { c0 = rgb(6, 0, 0); c1 = rgb(64, 6, 4); c2 = rgb(170, 30, 12); c3 = rgb(255, 120, 24); c4 = rgb(255, 210, 110); }
  if (t < 0.25f) return lerp565(c0, c1, t / 0.25f);
  if (t < 0.55f) return lerp565(c1, c2, (t - 0.25f) / 0.30f);
  if (t < 0.80f) return lerp565(c2, c3, (t - 0.55f) / 0.25f);
  return lerp565(c3, c4, (t - 0.80f) / 0.20f);
}

// width of a string in one of the numbered fonts (1 = 8 px, 2 = 16 px, 4 = 26 px)
int textW(lgfx::LovyanGFX& g, const String& s, int font) {
  return g.textWidth(s.c_str(), lgfx::fontdata[font]);
}

String fitText(const String& s, int maxW, int font) {
  if (textW(tft, s, font) <= maxW) return s;
  String t = s;
  while (t.length() > 1 && textW(tft, t + "..", font) > maxW) t.remove(t.length() - 1);
  return t + "..";
}

void setLed(bool r, bool g, bool b) { halLed(r, g, b); }

void updateLed() {
  if (rig.ptt)         setLed(true, false, false);
  else if (rig.online) setLed(false, true, false);
  else                 setLed(false, false, true);
}

// ============================================================================
// Hamlib rigctld client (runs on the main loop, core 1)
// ============================================================================
WiFiClient rc;
int rigTimeouts = 0;
uint32_t lastGoodReply = 0;
uint32_t rigLastTry = 0;
bool strengthUnsupported = false, powerUnsupported = false, swrUnsupported = false;
uint8_t strengthErrs = 0, powerErrs = 0, swrErrs = 0;   // error replies in a row; 3 = unsupported

void setOnline(bool on) {
  if (rig.online != on) {
    rig.online = on;
    dSub = dScope = dMeter = true;
    updateLed();
  }
}

bool rigConnect() {
  if (rc.connected()) return true;
  if (millis() - rigLastTry < 3000) return false;
  rigLastTry = millis();
  rc.stop();
  if (!rc.connect(S.host.c_str(), RIG_PORT, 1500)) return false;
  rc.setTimeout(300);
  rc.setNoDelay(true);
  rigTimeouts = 0;
  capsPending = true;
  // ask again for readings an earlier connection refused (jeSDR may have been starting up)
  strengthUnsupported = powerUnsupported = swrUnsupported = false;
  strengthErrs = powerErrs = swrErrs = 0;
  return true;
}

void rigDrop() {
  rc.stop();
  setOnline(false);
}

// Send one rigctld command as a single packet. A send that fails (the socket's buffers full,
// as happens when the network is short of memory) counts as a timeout right away instead of
// waiting 300 ms for a reply that can't come.
bool rigSend(const char* cmd) {
  char b[64];
  int n = snprintf(b, sizeof b, "%s\n", cmd);
  if (n <= 0 || n >= (int)sizeof b) return false;
  if (rc.write((const uint8_t*)b, n) == (size_t)n) return true;
  if (++rigTimeouts >= 3) rigDrop();
  return false;
}

RigResult rigQuery(const char* cmd, String out[], int n) {
  if (!rigConnect()) return RIG_TIMEOUT;
  while (rc.available()) rc.read();
  if (!rigSend(cmd)) return RIG_TIMEOUT;
  for (int i = 0; i < n; i++) {
    String s = rc.readStringUntil('\n');
    if (s.length() == 0) {
      if (++rigTimeouts >= 3) rigDrop();
      return RIG_TIMEOUT;
    }
    s.trim();
    if (s.startsWith("RPRT")) {          // error reply, e.g. "RPRT -11"
      rigTimeouts = 0;
      lastGoodReply = millis();
      return RIG_ERR;
    }
    out[i] = s;
  }
  rigTimeouts = 0;
  lastGoodReply = millis();
  setOnline(true);
  return RIG_OK;
}

bool rigSet(const char* cmd) {
  if (DEMO_MODE) return true;
  if (!rigConnect()) return false;
  while (rc.available()) rc.read();
  if (!rigSend(cmd)) return false;
  String s = rc.readStringUntil('\n');
  s.trim();
  if (s.length() == 0) { if (++rigTimeouts >= 3) rigDrop(); return false; }
  lastGoodReply = millis();
  return s == "RPRT 0";
}

void setFreq(uint32_t f) {
  if (f < 100000 || f > 60000000) return;
  rig.freq = f;
  int b = bandIndex(f);
  if (b >= 0) bandMem[b] = f;
  char cmd[24];
  snprintf(cmd, sizeof cmd, "F %lu", (unsigned long)f);
  rigSet(cmd);
  dHeader = dScope = true;
}

void consoleQueue(const char* s);

void setMode(const char* m) {
  if (DEMO_MODE || consoleOk) {                   // jeSDR console: every mode, FT8 included
    strncpy(jmode, m, sizeof jmode - 1);          // optimistic; the next "?MODE" confirms
    char cmd[24];
    snprintf(cmd, sizeof cmd, "mode %s", m);
    consoleQueue(cmd);
  } else if (!isJeOnlyMode(m)) {                  // console unreachable: Hamlib can do the basic modes
    const char* h = !strcmp(m, "DIGI") ? "PKTUSB" : m;
    strncpy(rig.mode, h, sizeof rig.mode - 1);
    char cmd[24];
    snprintf(cmd, sizeof cmd, "M %s 0", h);
    rigSet(cmd);
  }
  dHeader = dSub = dCtl = true;
}

void pushSample(int db, bool tx) {
  hist[histHead] = (int8_t)constrain(db, DB_MIN, DB_MAX);
  histTx[histHead] = tx;
  histHead = (histHead + 1) % HIST;
  dScope = true;
}

void simulateMeter() {
  static float level = -40;
  static uint32_t burstUntil = 0;
  if (millis() > burstUntil && random(100) < 3) burstUntil = millis() + random(800, 4000);
  float target = (millis() < burstUntil) ? random(-6, 30) : random(-48, -36);
  level += (target - level) * 0.35f;
  rig.strength = (int)level;
  rig.strengthOk = true;
  pushSample(rig.strength, false);
  setOnline(true);
  dMeter = true;
}

void pollRig() {
  static uint32_t last = 0;
  static uint8_t phase = 0;
  if (millis() - last < POLL_MS) return;
  last = millis();

  if (DEMO_MODE) { simulateMeter(); return; }
  if (WiFi.status() != WL_CONNECTED) { setOnline(false); return; }
  if (!rc.connected()) {
    setOnline(false);
    if (!rigConnect()) return;
  }

  String r[2];
  switch (phase++ % 4) {
    case 0:
      if (rigQuery("f", r, 1) == RIG_OK) {
        uint32_t f = (uint32_t)strtod(r[0].c_str(), nullptr);
        if (f && f != rig.freq) {
          rig.freq = f;
          int b = bandIndex(f);
          if (b >= 0) bandMem[b] = f;
          dHeader = dScope = true;
        }
      }
      break;
    case 1:
      if (rigQuery("m", r, 2) == RIG_OK) {
        if (strcmp(rig.mode, r[0].c_str())) { strncpy(rig.mode, r[0].c_str(), sizeof rig.mode - 1); dHeader = true; }
        int pb = r[1].toInt();
        if (pb != rig.passband) { rig.passband = pb; dSub = dCtl = true; }
      }
      break;
    case 2:
      if (rigQuery("t", r, 1) == RIG_OK) {
        bool p = r[0].toInt() != 0;
        if (p != rig.ptt) { rig.ptt = p; dMeter = dHeader = true; updateLed(); }
      }
      break;
    default:
      if (capsPending) discoverCaps();
      else pollNextCtl();
      break;
  }

  if (!rig.ptt) {
    if (!strengthUnsupported) {
      RigResult res = rigQuery("l STRENGTH", r, 1);
      if (res == RIG_OK) {
        strengthErrs = 0;
        rig.strength = r[0].toInt();
        rig.strengthOk = true;
        pushSample(rig.strength, false);
        dMeter = true;
      } else if (res == RIG_ERR && ++strengthErrs >= 3) {
        strengthUnsupported = true;
        rig.strengthOk = false;
        dMeter = true;
      }
    }
  } else {
    if (!powerUnsupported) {
      RigResult res = rigQuery("l RFPOWER_METER_WATTS", r, 1);
      if (res == RIG_OK) { powerErrs = 0; rig.watts = r[0].toFloat(); }
      else if (res == RIG_ERR && ++powerErrs >= 3) { powerUnsupported = true; rig.watts = -1; }
    }
    if (!swrUnsupported) {
      RigResult res = rigQuery("l SWR", r, 1);
      if (res == RIG_OK) { swrErrs = 0; rig.swr = r[0].toFloat(); }
      else if (res == RIG_ERR && ++swrErrs >= 3) { swrUnsupported = true; rig.swr = -1; }
    }
    pushSample(DB_MAX, true);
    dMeter = true;
  }

  if (millis() - lastGoodReply > 3000) setOnline(false);
}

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

inline void iqComplex(float I, float Q) {
  iqLastMs = millis();
  cwSample(I, Q);
  if (!collecting) {
    if (fftPending || millis() - lastFftMs < WF_LINE_MS) return;
    collecting = true;
    fftFill = 0;
  }
  fRe[fftFill] = I * win[fftFill];
  fIm[fftFill] = Q * win[fftFill];
  if (++fftFill == FFT_N) {
    collecting = false;
    lastFftMs = millis();
    runFft();
  }
}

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
  collecting = false; ddsHz = 0;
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

// ============================================================================
// Operator controls: logic
// ============================================================================
bool isCwMode() { return !strncmp(curMode(), "CW", 2); }
bool isDigMode() { const char* m = curMode(); return !strncmp(m, "DIG", 3) || isJeOnlyMode(m); }
int modeFamily() { return isCwMode() ? 1 : (isDigMode() ? 2 : 0); }
const Page* curPages() { return isCwMode() ? PAGES_CW : (isDigMode() ? PAGES_DIG : PAGES_STD); }

int ft8Count = 0;                // decodes in the list (filled by the WSJT-X UDP listener)
bool ft8Unseen = false;          // new decodes since the list was last opened
bool scopeReset = false;
bool iqPaused = false;                    // true while an update needs the memory and bandwidth
void updateIqWanted() { iqWanted = (S.wf || cwOn) && !iqPaused; }
int cwWpm() { return (int)lroundf(1200.0f / (cwDitBlocks * CW_BLOCK_MS)); }

bool rigHas(const String& list, const char* name) {
  if (!capsKnown) return true;                    // unknown: offer it, errors are harmless
  String hay = " " + list + " ";
  return hay.indexOf(String(" ") + name + " ") >= 0;
}

bool ctlSupported(int id) {
  const Ctl& c = CTL[id];
  // in jeSDR's own data modes the filter belongs to the decoder; a Hamlib "M USB <width>"
  // would also drop the radio out of FT8
  if (c.kind == K_FILTER && isJeOnlyMode(curMode())) return false;
  if (DEMO_MODE) return true;
  switch (c.kind) {
    case K_LEVEL: case K_AGC:      return rigHas(rigLevels, c.name);
    case K_CONSOLE:                return consoleOk;
    case K_FUNC:                   return rigHas(rigFuncs, c.name);
    case K_TCIFUNC: case K_OFFSET: return tciUp;
    default:                       return true;
  }
}

const char* agcName(int v) {
  switch (v) {
    case 0: return "OFF"; case 1: return "SFAST"; case 2: return "FAST"; case 3: return "SLOW";
    case 4: return "USER"; case 5: return "MED"; case 6: return "AUTO";
  }
  return "--";
}

String bwText(int pb) {
  char b[12];
  if (pb >= 1000) snprintf(b, sizeof b, "%.1fk", pb / 1000.0f);
  else snprintf(b, sizeof b, "%d", pb);
  return String(b);
}

String ctlValue(int id, bool longForm) {
  const Ctl& c = CTL[id];
  if (!ctlSupported(id)) return "n/a";
  switch (c.kind) {
    case K_LEVEL: case K_CONSOLE:
      if (!c.known) return "--";
      if (c.isFloat) return String((int)lroundf(c.value * 100)) + "%";
      return String((int)lroundf(c.value)) + (longForm ? c.unit : "");
    case K_FUNC: case K_TCIFUNC: case K_SPLIT:
      if (!c.known) return "--";
      return c.on ? "ON" : "OFF";
    case K_AGC:
      return c.known ? agcName((int)c.value) : "--";
    case K_FILTER:
      return bwText(rig.passband);
    case K_LOCAL:
      if (!cwOn) return "OFF";
      return cwLocked ? String(cwWpm()) + (longForm ? " wpm" : "w") : String("ON");
    case K_ACTION:
      if (id == C_MACRO) return macroSetName(false);
      if (id == C_ZERO) {
        double hz = zeroBeatHz();
        if (!cwOn) return "OFF";
        if (!hz) return "--";
        char b[16];
        snprintf(b, sizeof b, "%+d", (int)lround(hz - (double)rig.freq));
        return String(b);
      }
      if (id == C_HEARD) return heardN ? String(heardN) : String("MAP");
      if (id == C_MEM) return "LIST";
      if (id == C_SPOTS) return String(spotCount());
      return ft8Count ? String(ft8Count) : String("--");
    case K_OFFSET: {
      if (!c.on && !longForm) return "OFF";
      char b[16];
      snprintf(b, sizeof b, "%+d%s", c.offset, longForm ? " Hz" : "");
      return String(b);
    }
  }
  return "";
}

bool ctlActive(int id) {
  const Ctl& c = CTL[id];
  if (c.kind == K_LOCAL)  return cwOn;
  if (c.kind == K_ACTION) return (id == C_FT8 && ft8Unseen) || (id == C_ZERO && cwOn && cwLocked);
  return (c.kind == K_FUNC || c.kind == K_TCIFUNC || c.kind == K_SPLIT || c.kind == K_OFFSET) && c.known && c.on;
}

void ctlSendLevel(int id) {
  Ctl& c = CTL[id];
  if (c.kind == K_CONSOLE) {                      // coalesced: the console task sends the latest value
    conIfPending = (int)lroundf(c.value);
    conIfAt = millis();
    return;
  }
  char cmd[48];
  if (c.isFloat) snprintf(cmd, sizeof cmd, "L %s %.2f", c.name, c.value);
  else snprintf(cmd, sizeof cmd, "L %s %d", c.name, (int)lroundf(c.value));
  rigSet(cmd);
}

void ctlSendOffset(int id) {
  Ctl& c = CTL[id];
  char cmd[48];
  snprintf(cmd, sizeof cmd, "%s_offset:0,%d;", c.name, c.offset);
  tciQueue(cmd);
  snprintf(cmd, sizeof cmd, "%s_enable:0,%s;", c.name, c.on ? "true" : "false");
  tciQueue(cmd);
}

void levelRange(const Ctl& c, float& mn, float& mx, float& step) {
  if (c.isFloat) { mn = 0; mx = 1; step = 0.05f; }
  else { mn = c.minV; mx = c.maxV; step = c.stepV; }
}

void ctlStep(int id, int dir) {
  Ctl& c = CTL[id];
  if (c.kind == K_LEVEL || c.kind == K_CONSOLE) {
    float mn, mx, step;
    levelRange(c, mn, mx, step);
    c.value = constrain(c.value + dir * step, mn, mx);
    c.known = true;
    ctlSendLevel(id);
  } else if (c.kind == K_OFFSET) {
    c.offset = constrain(c.offset + dir * (int)c.stepV, (int)c.minV, (int)c.maxV);
    c.on = c.known = true;
    ctlSendOffset(id);
  }
  dCtl = dSub = dPanel = true;
}

void ctlSetFraction(int id, float t) {
  Ctl& c = CTL[id];
  t = constrain(t, 0.0f, 1.0f);
  if (c.kind == K_LEVEL || c.kind == K_CONSOLE) {
    float mn, mx, step;
    levelRange(c, mn, mx, step);
    if (c.isFloat) step = 0.01f;
    c.value = constrain(roundf((mn + t * (mx - mn)) / step) * step, mn, mx);
    c.known = true;
    ctlSendLevel(id);
  } else if (c.kind == K_OFFSET) {
    c.offset = (int)(c.minV + t * (c.maxV - c.minV)) / 10 * 10;
    c.on = c.known = true;
    ctlSendOffset(id);
  }
  dCtl = dSub = dPanel = true;
}

void filterPresets(const int*& p, int& n) {
  static const int SSB[] = {1800, 2100, 2400, 2700, 3000};
  static const int CWP[] = {250, 500, 800, 1200, 2400};
  static const int AMP[] = {4000, 6000, 9000};
  static const int FMP[] = {10000, 15000};
  if (isCwMode())                   { p = CWP; n = 5; }
  else if (!strcmp(rig.mode, "AM")) { p = AMP; n = 3; }
  else if (!strcmp(rig.mode, "FM")) { p = FMP; n = 2; }
  else                              { p = SSB; n = 5; }
}

void openPanel(int id) {
  panelCtl = id;
  panelTouched = millis();
  dCtl = dPanel = true;
}

void closePanel() {
  if (panelCtl < 0) return;
  panelCtl = -1;
  dCtl = true;
  scopeRepaint = true;
}

void ctlTap(int id) {
  if (id < 0 || !ctlSupported(id)) return;
  Ctl& c = CTL[id];
  char cmd[48];
  switch (c.kind) {
    case K_LEVEL: case K_OFFSET: case K_CONSOLE:
      if (panelCtl == id) closePanel(); else openPanel(id);
      return;
    case K_FUNC:
      c.on = !c.on; c.known = true;
      snprintf(cmd, sizeof cmd, "U %s %d", c.name, c.on ? 1 : 0);
      rigSet(cmd);
      break;
    case K_TCIFUNC:
      c.on = !c.on; c.known = true;
      snprintf(cmd, sizeof cmd, "%s:0,%s;", c.name, c.on ? "true" : "false");
      tciQueue(cmd);
      break;
    case K_AGC: {
      const int seq[] = {2, 5, 3, 0};             // FAST, MED, SLOW, OFF
      int i = 0;
      while (i < 4 && seq[i] != (int)c.value) i++;
      c.value = seq[(i + 1) % 4];
      c.known = true;
      snprintf(cmd, sizeof cmd, "L AGC %d", (int)c.value);
      rigSet(cmd);
      break;
    }
    case K_FILTER: {
      const int* p; int n;
      filterPresets(p, n);
      int i = 0;
      while (i < n && p[i] <= rig.passband) i++;
      rig.passband = p[i % n];
      snprintf(cmd, sizeof cmd, "M %s %d", rig.mode, rig.passband);
      rigSet(cmd);
      break;
    }
    case K_SPLIT:
      c.on = !c.on; c.known = true;
      rigSet(c.on ? "S 1 VFOB" : "S 0 VFOA");
      if (!c.on) { splitTxHz = 0; splitFromSpot = false; }
      break;
    case K_LOCAL:                                   // CW decoder on / off
      cwOn = !cwOn;
      updateIqWanted();
      scopeReset = true;
      break;
    case K_ACTION:                                  // FT8 decode list / macros / map / zero-beat
      if (id == C_MACRO) showMacros();
      else if (id == C_HEARD) showHeard();
      else if (id == C_MEM) showMem();
      else if (id == C_SPOTS) showSpotList();
      else if (id == C_ZERO) { zeroBeat(); dCtl = true; }
      else showDecodes();
      return;
  }
  dCtl = dSub = true;
  if (wfMode()) scopeRepaint = true;
}

// read one control back from rigctld; marks the UI dirty only if something changed
void ctlRead(int id) {
  Ctl& c = CTL[id];
  String r[2];
  char cmd[40];
  float oldV = c.value; bool oldOn = c.on, oldKnown = c.known;
  switch (c.kind) {
    case K_LEVEL: case K_AGC:
      snprintf(cmd, sizeof cmd, "l %s", c.name);
      if (rigQuery(cmd, r, 1) != RIG_OK) return;
      if (c.kind == K_LEVEL) c.isFloat = r[0].indexOf(".") >= 0;
      c.value = r[0].toFloat();
      break;
    case K_FUNC:
      snprintf(cmd, sizeof cmd, "u %s", c.name);
      if (rigQuery(cmd, r, 1) != RIG_OK) return;
      c.on = r[0].toInt() != 0;
      break;
    case K_SPLIT:
      if (rigQuery("s", r, 2) != RIG_OK) return;
      c.on = r[0].toInt() != 0;
      break;
    default:
      return;
  }
  c.known = true;
  if (c.value != oldV || c.on != oldOn || !oldKnown) {
    dCtl = dSub = true;
    if (panelCtl == id) dPanel = true;
  }
}

void discoverCaps() {
  String r[1];
  RigResult a = rigQuery("L ?", r, 1);
  if (a == RIG_OK) rigLevels = r[0];
  RigResult b = rigQuery("U ?", r, 1);
  if (b == RIG_OK) rigFuncs = r[0];
  if (a == RIG_TIMEOUT || b == RIG_TIMEOUT) return;          // try again next round
  capsKnown = (a == RIG_OK && b == RIG_OK);
  capsPending = false;
  Serial.printf("rigctld levels: %s\nrigctld funcs: %s\n", rigLevels.c_str(), rigFuncs.c_str());
  dCtl = true;
}

// round-robin: the visible page plus the controls shown as status badges
void pollNextCtl() {
  static uint8_t rr = 0;
  int list[8], n = 0;
  const Page& pg = curPages()[pageIdx];
  for (int i = 0; i < 4; i++) if (pg.ids[i] >= 0) list[n++] = pg.ids[i];
  const int extra[] = {C_NR, C_NB, C_AGC, C_SPLIT};
  for (int e : extra) {
    bool dup = false;
    for (int k = 0; k < n; k++) if (list[k] == e) dup = true;
    if (!dup) list[n++] = e;
  }
  for (int tries = 0; tries < n; tries++) {
    int id = list[rr++ % n];
    CtlKind k = CTL[id].kind;
    if (k != K_LEVEL && k != K_FUNC && k != K_AGC && k != K_SPLIT) continue;
    if (!ctlSupported(id)) continue;
    if (id == panelCtl && millis() - panelTouched < 1500) continue;   // don't fight the user
    ctlRead(id);
    return;
  }
}

void demoControls() {
  for (int i = 0; i < C_COUNT; i++) CTL[i].known = true;
  CTL[C_VOL].value = 0.6f;  CTL[C_IFG].value = 60;  CTL[C_AGC].value = 5;
  CTL[C_SQL].value = 0.0f;  CTL[C_DRIVE].value = 0.8f; CTL[C_MIC].value = 0.5f;
  CTL[C_WPM].value = 20;    CTL[C_NR].on = true;
}

// ============================================================================
// jeSDR console client (TCP 8081), own task on core 0
//
// The console takes one connection at a time, so the task uses short sessions:
// connect, send any queued commands plus "?MODE", read the "MODE <name>" reply,
// hang up. Every ~2 s while the radio is reachable, at once when a command is queued.
// It also adds this display to jeSDR's WSJTX_UDP list (append only) so FT8
// decodes are sent here.
// ============================================================================
const int CON_Q = 6;
char conQ[CON_Q][160];
volatile uint8_t conQHead = 0, conQTail = 0;
volatile bool conRestart = false;
char conHost[64] = RIG_HOST;

void consoleQueue(const char* s) {
  if (DEMO_MODE) return;
  uint8_t n = (conQHead + 1) % CON_Q;
  if (n == conQTail) return;
  strncpy(conQ[conQHead], s, 159);
  conQ[conQHead][159] = 0;
  conQHead = n;
}

// one console session; with `want`, waits for the reply line starting with it
bool consoleExchange(const char* text, const char* want, char* out, int outLen) {
  WiFiClient c;
  if (!c.connect(conHost, CONSOLE_PORT, 800)) return false;
  c.setNoDelay(true);
  c.setTimeout(500);
  String banner = c.readStringUntil('\n');        // "jesdr <version>"
  if (banner.indexOf("in use") >= 0) { c.stop(); return false; }
  c.print(text);
  bool ok = (want == nullptr);
  size_t wl = want ? strlen(want) : 0;
  uint32_t t0 = millis();
  while (want && millis() - t0 < 1200) {
    String l = c.readStringUntil('\n');
    if (!l.length()) break;
    l.trim();
    if (!strncasecmp(l.c_str(), want, wl) && (l.length() == wl || l.charAt(wl) == ' ')) {
      strncpy(out, l.c_str(), outLen - 1);
      out[outLen - 1] = 0;
      ok = true;
      break;
    }
  }
  if (!want) delay(80);                           // let the radio read the commands first
  c.stop();
  return ok;
}

void registerFeed() {
  feedTried = true;
  String me = WiFi.localIP().toString() + ":" + WSJTX_UDP_PORT;
  char line[200];
  if (!consoleExchange("?WSJTX_UDP\n", "WSJTX_UDP", line, sizeof line)) return;
  String list = String(line + 9);
  list.trim();
  if (list.indexOf(me) >= 0) { feedRegistered = true; return; }
  if (list.length()) list += ";";                 // keep everyone else's destinations
  list += me;
  String cmd = "WSJTX_UDP " + list + "\n";
  if (consoleExchange(cmd.c_str(), nullptr, nullptr, 0)) {
    feedRegistered = true;
    Serial.printf("jeSDR WSJTX_UDP is now: %s\n", list.c_str());
  }
}

// ----- macros, loaded from jeSDR's own settings (CWM1-8, RTM1-8, MYCALL, MYGRID) -----
char cwMacro[8][100];
char rtMacro[8][100];
char myCall[16] = "";
char myGrid[10] = "";
volatile bool macroFetch = false;
volatile bool macrosLoaded = false;
volatile bool macroDirty = false;
volatile int conIfPending = -1;   // IF gain waiting to be sent, -1 = none
volatile uint32_t conIfAt = 0;    // last local change (don't let a poll overwrite it)

void initMacroDefaults() {
  // CW: jeSDR's documented defaults. RTTY/PSK: jeSDR's CQ default plus fallbacks
  // used only until the radio's own macros have been read.
  const char* cw[8] = {"CQ|CQ CQ CQ DE {MYCALL} {MYCALL} K", "ANS|{CALL} DE {MYCALL} {MYCALL} K",
                       "RPT|{CALL} TU UR {RST} {RST} 73 DE {MYCALL} K", "TU|{CALL} TU 73 DE {MYCALL} SK",
                       "QRZ|QRZ? DE {MYCALL} K", "AGN|AGN? K", "GRID|{CALL} GRID {MYGRID} {MYGRID} K", "MYCALL|{MYCALL}"};
  const char* rt[8] = {"CQ|CQ CQ CQ DE {MYCALL} {MYCALL} {MYCALL} K", "ANS|{CALL} {CALL} DE {MYCALL} {MYCALL} K",
                       "RPT|{CALL} DE {MYCALL} UR {RST} {RST} K", "TU|{CALL} TU 73 DE {MYCALL} SK",
                       "QRZ|QRZ? DE {MYCALL} K", "AGN|AGN? AGN? K", "TEST|TEST {MYCALL} {MYCALL} TEST",
                       "EXCH|{CALL} {RST} {RST} {MYCALL}"};
  for (int i = 0; i < 8; i++) {
    strncpy(cwMacro[i], cw[i], 99); cwMacro[i][99] = 0;
    strncpy(rtMacro[i], rt[i], 99); rtMacro[i][99] = 0;
  }
}

void fetchMacros() {
  static const char* names[18] = {"CWM1", "CWM2", "CWM3", "CWM4", "CWM5", "CWM6", "CWM7", "CWM8",
                                  "RTM1", "RTM2", "RTM3", "RTM4", "RTM5", "RTM6", "RTM7", "RTM8",
                                  "MYCALL", "MYGRID"};
  WiFiClient c;
  if (!c.connect(conHost, CONSOLE_PORT, 800)) return;
  c.setNoDelay(true);
  c.setTimeout(500);
  String banner = c.readStringUntil('\n');
  if (banner.indexOf("in use") >= 0) { c.stop(); return; }
  String q;
  for (int i = 0; i < 18; i++) { q += "?"; q += names[i]; q += "\n"; }
  c.print(q.c_str());
  int found = 0;
  uint32_t t0 = millis();
  while (found < 18 && millis() - t0 < 2500) {
    String l = c.readStringUntil('\n');
    if (!l.length()) break;
    l.trim();
    for (int i = 0; i < 18; i++) {
      size_t n = strlen(names[i]);
      if (strncasecmp(l.c_str(), names[i], n) || (l.length() != n && l.charAt(n) != ' ')) continue;
      const char* v = l.c_str() + n;
      while (*v == ' ') v++;
      char* dst = i < 8 ? cwMacro[i] : (i < 16 ? rtMacro[i - 8] : (i == 16 ? myCall : myGrid));
      size_t cap = i < 16 ? 100 : (i == 16 ? sizeof myCall : sizeof myGrid);
      if (i < 16 && !*v) break;                   // keep the default for an empty macro
      strncpy(dst, v, cap - 1);
      dst[cap - 1] = 0;
      found++;
      break;
    }
  }
  c.stop();
  if (found) { macrosLoaded = true; macroDirty = true; }
}

// poll session: queued commands, then "?MODE" and "?IF"; false if the console didn't answer
// Supply voltage and current from the radio's INA260 power monitor, when it has one: jeSDR's
// "status" reply then has a line "supply 13.82 V  2.10 A (INA260)". Written by the console task.
volatile float supplyV = 0, supplyA = 0;
volatile bool supplyOk = false, supplyDirty = false;

bool consolePoll(const char* text, char* modeLine, int ml, char* ifLine, int il) {
  modeLine[0] = ifLine[0] = 0;
  bool gotSupply = false;
  WiFiClient c;
  if (!c.connect(conHost, CONSOLE_PORT, 800)) return false;
  c.setNoDelay(true);
  c.setTimeout(500);
  String banner = c.readStringUntil('\n');
  if (banner.indexOf("in use") >= 0) { c.stop(); return false; }
  c.print(text);
  uint32_t t0 = millis();
  while (millis() - t0 < 1200 && !(modeLine[0] && ifLine[0])) {
    String l = c.readStringUntil('\n');
    if (!l.length()) break;
    l.trim();
    if (!strncasecmp(l.c_str(), "MODE ", 5)) { strncpy(modeLine, l.c_str(), ml - 1); modeLine[ml - 1] = 0; }
    else if (!strncasecmp(l.c_str(), "IF ", 3)) { strncpy(ifLine, l.c_str(), il - 1); ifLine[il - 1] = 0; }
    else if (!strncasecmp(l.c_str(), "supply ", 7)) {
      float v, a;
      if (sscanf(l.c_str() + 7, "%f V %f A", &v, &a) == 2) {
        if (!supplyOk || (int)(v * 10) != (int)(supplyV * 10) || (int)(a * 10) != (int)(supplyA * 10)) supplyDirty = true;
        supplyV = v;
        supplyA = a;
        gotSupply = true;
      }
    }
  }
  c.stop();
  // "status" comes before "?MODE": with the MODE line and no supply line, there's no INA260
  if (modeLine[0] && gotSupply != supplyOk) { supplyOk = gotSupply; supplyDirty = true; }
  return modeLine[0] != 0;
}

void consoleTask(void*) {
  uint32_t lastPoll = 0, interval = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(50));
    if (conRestart) {
      conRestart = false;
      consoleOk = false;
      feedRegistered = feedTried = false;
      interval = 0;
    }
    if (WiFi.status() != WL_CONNECTED || !rig.online) continue;
    if (macroFetch) { macroFetch = false; fetchMacros(); }
    bool pending = conQTail != conQHead || conIfPending >= 0;
    if (!pending && millis() - lastPoll < interval) continue;
    lastPoll = millis();

    char text[1100];
    int o = 0;
    while (conQTail != conQHead && o < 900) {
      o += snprintf(text + o, sizeof text - o, "%s\n", conQ[conQTail]);
      conQTail = (conQTail + 1) % CON_Q;
    }
    int ifSet = conIfPending;
    conIfPending = -1;
    if (ifSet >= 0) o += snprintf(text + o, sizeof text - o, "IF %d\n", ifSet);
    snprintf(text + o, sizeof text - o, "status\n?MODE\n?IF\n");   // status: the INA260 supply line
    char line[64], ifl[32];
    if (consolePoll(text, line, sizeof line, ifl, sizeof ifl)) {
      if (ifl[0] && millis() - conIfAt > 2500) {  // "IF 60"
        int v = atoi(ifl + 3);
        Ctl& g = CTL[C_IFG];
        if (!g.known || (int)g.value != v) { g.value = v; g.known = true; ctlTciDirty = true; }
      }
      char m[10];
      const char* v = line + 4;
      while (*v == ' ') v++;
      int k = 0;
      while (*v && *v != ' ' && k < 9) m[k++] = toupper(*v++);
      m[k] = 0;
      if (k && strcmp(m, jmode)) { strncpy(jmode, m, sizeof jmode - 1); jmodeChanged = true; }
      if (!consoleOk) { consoleOk = true; jmodeChanged = true; }
      interval = 2000;
      if (AUTO_WSJTX_FEED && !feedTried) registerFeed();
    } else {
      if (consoleOk) { consoleOk = false; jmodeChanged = true; }
      interval = 10000;                           // console off, busy, or an older jeSDR
    }
  }
}

// ============================================================================
// Spots: POTA activators (api.pota.app) and a DX cluster or Reverse Beacon Network feed,
// fetched on core 0 and drawn as callsign labels along the top of the spectrum
// ============================================================================
enum { SP_POTA = 0, SP_CLUSTER, SP_RBN };
const int SPOT_MAX = 64;
Spot spots[SPOT_MAX];
portMUX_TYPE spotMux = portMUX_INITIALIZER_UNLOCKED;
char spotStatus[64] = "";
volatile bool spotRestart = false;            // spot settings changed

const char* const CLUSTER_NAME[] = {"Off", "VE7CC", "RBN CW", "RBN digital", "Custom"};
const char* const CLUSTER_HOST[] = {"", "dxc.ve7cc.net:23", "telnet.reversebeacon.net:7000",
                                    "telnet.reversebeacon.net:7001", ""};

String clusterHostPort() { return S.cluster == 4 ? S.clusterHost : String(CLUSTER_HOST[S.cluster]); }

void setSpotStatus(const char* t) {
  strncpy(spotStatus, t, sizeof spotStatus - 1);
  spotStatus[sizeof spotStatus - 1] = 0;
}

// add or refresh a spot; only the stretch of spectrum around the dial is kept
volatile uint32_t spotGen = 0;               // changes whenever the spot list does

void spotAdd(uint32_t hz, const char* call, uint8_t src, uint32_t life, const char* mode, const char* info, uint32_t txHz) {
  if (!hz || !call[0]) return;
  uint32_t dial = rig.freq;
  if (dial && (hz + 300000 < dial || hz > dial + 300000)) return;
  uint32_t now = millis();
  portENTER_CRITICAL(&spotMux);
  int slot = -1;
  for (int i = 0; i < SPOT_MAX && slot < 0; i++)
    if (spots[i].hz && !strcmp(spots[i].call, call) && labs((long)spots[i].hz - (long)hz) < 3000) slot = i;
  for (int i = 0; i < SPOT_MAX && slot < 0; i++)
    if (!spots[i].hz || now - spots[i].ms > spots[i].life) slot = i;
  if (slot < 0) {
    slot = 0;
    for (int i = 1; i < SPOT_MAX; i++) if (spots[i].ms < spots[slot].ms) slot = i;
  }
  Spot& sp = spots[slot];
  // a POTA spot outranks a cluster or RBN spot of the same station (it carries the park)
  if (!(sp.hz && sp.src == SP_POTA && src != SP_POTA && !strcmp(sp.call, call))) sp.src = src;
  sp.hz = hz;
  strncpy(sp.call, call, sizeof sp.call - 1);
  sp.call[sizeof sp.call - 1] = 0;
  sp.ms = now;
  sp.life = life;
  if (mode && *mode) { strncpy(sp.mode, mode, sizeof sp.mode - 1); sp.mode[sizeof sp.mode - 1] = 0; }
  else if (src != SP_POTA || !sp.mode[0]) sp.mode[0] = 0;
  if (info && *info) { strncpy(sp.info, info, sizeof sp.info - 1); sp.info[sizeof sp.info - 1] = 0; }
  else if (src != SP_POTA) sp.info[0] = 0;
  sp.txHz = txHz;
  portEXIT_CRITICAL(&spotMux);
  spotGen++;
}

int spotCount() {
  uint32_t now = millis();
  int n = 0;
  for (auto& sp : spots) if (sp.hz && now - sp.ms <= sp.life) n++;
  return n;
}

void spotsClear(int src) {                   // src < 0: all
  portENTER_CRITICAL(&spotMux);
  for (auto& sp : spots) if (src < 0 || sp.src == src) sp.hz = 0;
  portEXIT_CRITICAL(&spotMux);
  spotGen++;
}

Spot spotScratch[SPOT_MAX];     // the spectrum labels and the spot list take turns with this

int spotSnapshot(Spot* out) {
  uint32_t now = millis();
  int n = 0;
  portENTER_CRITICAL(&spotMux);
  for (auto& sp : spots) if (sp.hz && now - sp.ms <= sp.life) out[n++] = sp;
  portEXIT_CRITICAL(&spotMux);
  return n;
}

// ---- Memory for HTTPS ------------------------------------------------------------------
// A TLS session needs about 45 KB of heap: two 16 KB record buffers plus the handshake.
// The classic ESP32 boards have no PSRAM, and with Wi-Fi, the IQ stream and the screen
// sprites running there isn't that much left. On those boards the frequency and meter
// sprites (about 32 KB) are released while a request runs; those two areas pause for a
// second or two and the waterfall keeps going. Every request checks the heap first and is
// skipped, not attempted, when it wouldn't fit.
#if defined(CONFIG_IDF_TARGET_ESP32)
const bool LOWMEM_BOARD = true;
#else
const bool LOWMEM_BOARD = false;
#endif
const uint32_t TLS_MIN_FREE = 52000, TLS_MIN_BLOCK = 20000;
// Boards without PSRAM can't fit HTTPS beside the waterfall and the IQ stream (a TLS session
// failed there with 70 KB free), so they fetch POTA and PSK Reporter over plain HTTP and do
// updates in a restart of their own (runMaintenance()).
bool lowMem() { return LOWMEM_BOARD && !halSpritePsram(); }

// Read the status line and skip the headers; returns the HTTP status, or -1.
int httpHeaders(Client& c, uint32_t t0, uint32_t limitMs) {
  char line[48];
  int ll = 0, nl = 0, status = -1;
  bool first = true;
  while (millis() - t0 < limitMs && nl < 2) {
    if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    char ch = c.read();
    if (first) {
      if (ch == '\n') {
        line[ll] = 0;
        first = false;
        const char* sp = strchr(line, ' ');
        if (sp) status = atoi(sp + 1);
      } else if (ch != '\r' && ll < (int)sizeof line - 1) line[ll++] = ch;
    }
    if (ch == '\n') nl++;
    else if (ch != '\r') nl = 0;
  }
  return nl >= 2 ? status : -1;
}
volatile bool spriteLoanReq = false, spriteLoaned = false;

TaskHandle_t tciTaskH = nullptr, conTaskH = nullptr, spotTaskH = nullptr;

void memReport(const char* what) {
  // MALLOC_CAP_8BIT: memory that data and network buffers can use (ESP.getFreeHeap() on the
  // classic ESP32 also counts instruction RAM, which they can't)
  Serial.printf("[mem] %s: free %u, largest block %u, lowest ever %u\n", what,
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT));
  if (!strcmp(what, "running") && tciTaskH)    // stack each task has never used (bytes): near 0 = too small
    Serial.printf("[mem] stack headroom: tci %u, console %u, spots %u, loop %u\n",
                  (unsigned)uxTaskGetStackHighWaterMark(tciTaskH), (unsigned)uxTaskGetStackHighWaterMark(conTaskH),
                  (unsigned)uxTaskGetStackHighWaterMark(spotTaskH), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
}

// Only one HTTPS session at a time: two would never fit on the boards without PSRAM.
portMUX_TYPE tlsMux = portMUX_INITIALIZER_UNLOCKED;
bool tlsBusy = false;

bool tlsTryLock(uint32_t waitMs) {
  uint32_t t0 = millis();
  for (;;) {
    bool got = false;
    portENTER_CRITICAL(&tlsMux);
    if (!tlsBusy) { tlsBusy = true; got = true; }
    portEXIT_CRITICAL(&tlsMux);
    if (got) return true;
    if (millis() - t0 >= waitMs) return false;
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

void tlsUnlock() {
  portENTER_CRITICAL(&tlsMux);
  tlsBusy = false;
  portEXIT_CRITICAL(&tlsMux);
}

// core 0: get room for a TLS session; false = busy or not enough memory, don't try
bool tlsBegin(const char* who) {
  if (!tlsTryLock(0)) return false;
  if (LOWMEM_BOARD && !halSpritePsram()) {
    spriteLoanReq = true;
    for (int i = 0; i < 100 && !spriteLoaned; i++) vTaskDelay(pdMS_TO_TICKS(20));
  }
  memReport(who);
  if (ESP.getFreeHeap() >= TLS_MIN_FREE && ESP.getMaxAllocHeap() >= TLS_MIN_BLOCK) return true;
  Serial.printf("[mem] %s skipped: not enough memory for HTTPS\n", who);
  tlsEnd();
  return false;
}

void tlsEnd() {
  spriteLoanReq = false;
  tlsUnlock();
}

// core 1, from loop(): hand the sprites over, and rebuild any sprite that is missing (after a
// loan or an update check) as soon as there is memory for it. The screen draws the frequency
// and meter directly meanwhile.
void spriteLoanPoll() {
  if (spriteLoanReq) {
    if (!spriteLoaned) {
      sprFreq.deleteSprite();
      sprMeter.deleteSprite();
      spriteLoaned = true;
    }
    return;
  }
  spriteLoaned = false;
  if (otaState == OTA_RUNNING) return;
  static uint32_t tryAt = 0;
  bool missS = !sprScope.getBuffer();
  bool missF = !lowMem() && !sprFreq.getBuffer(), missM = !lowMem() && !sprMeter.getBuffer();
  if (!(missS || missF || missM) || millis() - tryAt < 500) return;
  tryAt = millis();
  static uint32_t saidAt = 0;
  if (missS) {                                  // biggest first
    if (sprScope.createSprite(L.W, L.scoH)) { scopeReset = true; dScope = true; Serial.println("[mem] waterfall buffer back"); }
    else if (millis() - saidAt > 30000) { saidAt = millis(); Serial.println("[mem] no room for the waterfall buffer yet"); memReport("waterfall"); }
  }
  if (missF && sprFreq.createSprite(L.freq.w, L.freq.h)) dHeader = true;
  if (missM && sprMeter.createSprite(L.W, L.mtrH)) dMeter = true;
}

// core 1: free everything the main screen holds (sprites, IQ stream) for an update, and back
void updateMemory(bool give) {
  if (give) {
    iqPaused = true;
    updateIqWanted();
    delay(400);                                 // let the IQ stream wind down
    sprFreq.deleteSprite();
    sprMeter.deleteSprite();
    sprScope.deleteSprite();
  } else {
    iqPaused = false;
    updateIqWanted();
    dHeader = dMeter = dScope = true;           // spriteLoanPoll() rebuilds the sprites
  }
}

// ---- POTA: the public activator list, read as a stream (about 20 KB of JSON) ----
uint32_t potaDial = 0;

bool potaPoll() {
  if (lowMem()) return potaFetch();
  if (!tlsBegin("POTA")) { setSpotStatus("POTA: not enough free memory right now"); return false; }
  bool ok = potaFetch();
  tlsEnd();
  return ok;
}

bool potaFetch() {
  WiFiClient plain;
  WiFiClientSecure sec;
  sec.setInsecure();                         // public, read-only data
  bool tls = !lowMem();
  Client& c = tls ? (Client&)sec : (Client&)plain;
  c.setTimeout(8);
  if (!c.connect("api.pota.app", tls ? 443 : 80)) { setSpotStatus("POTA: can't reach api.pota.app"); return false; }
  // HTTP/1.0 so the body is not chunked
  c.print("GET /spot/activator HTTP/1.0\r\nHost: api.pota.app\r\nUser-Agent: jeSDR-Companion-Display\r\n"
          "Accept: application/json\r\nConnection: close\r\n\r\n");
  uint32_t t0 = millis();
  int st = httpHeaders(c, t0, 8000);
  if (st != 200) {
    c.stop();
    char t[64];
    if (!tls && st >= 300 && st < 400) snprintf(t, sizeof t, "POTA: api.pota.app needs HTTPS, which this board can't fit");
    else snprintf(t, sizeof t, "POTA: api.pota.app answered %d", st);
    setSpotStatus(t);
    return false;
  }
  char buf[48], key[16] = "", call[12] = "", freq[16] = "", pmode[8] = "", ref[12] = "";
  int bl = 0, count = 0;
  bool inStr = false, esc = false, haveStr = false;
  while (millis() - t0 < 15000) {
    if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    char ch = c.read();
    if (inStr) {
      if (esc) esc = false;
      else if (ch == '\\') esc = true;
      else if (ch == '"') { inStr = false; buf[bl] = 0; haveStr = true; }
      else if (bl < (int)sizeof buf - 1) buf[bl++] = ch;
      continue;
    }
    if (ch == '"') { inStr = true; bl = 0; continue; }
    if (ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t') continue;
    if (ch == ':' && haveStr) { strncpy(key, buf, sizeof key - 1); key[sizeof key - 1] = 0; haveStr = false; continue; }
    if (haveStr) {                           // a string value for the current key
      if (!strcmp(key, "activator")) { strncpy(call, buf, sizeof call - 1); call[sizeof call - 1] = 0; }
      else if (!strcmp(key, "frequency")) { strncpy(freq, buf, sizeof freq - 1); freq[sizeof freq - 1] = 0; }
      else if (!strcmp(key, "mode")) { strncpy(pmode, buf, sizeof pmode - 1); pmode[sizeof pmode - 1] = 0; }
      else if (!strcmp(key, "reference")) { strncpy(ref, buf, sizeof ref - 1); ref[sizeof ref - 1] = 0; }
      haveStr = false;
    }
    if (ch == '{') { call[0] = freq[0] = pmode[0] = ref[0] = 0; key[0] = 0; }
    else if (ch == '}') {
      double khz = atof(freq);
      if (call[0] && khz > 100) { spotAdd((uint32_t)(khz * 1000 + 0.5), call, SP_POTA, 180000, pmode, ref, 0); count++; }
      call[0] = freq[0] = pmode[0] = ref[0] = 0;
    }
  }
  c.stop();
  char t[48];
  snprintf(t, sizeof t, "POTA: %d activators on the air", count);
  setSpotStatus(t);
  return true;
}

// ---- DX cluster / RBN: "DX de SPOTTER:  14025.0  JA1ABC   comment   1234Z" ----
void clusterLine(const char* line, bool rbnFeed) {
  if (strncmp(line, "DX de ", 6)) return;
  const char* colon = strchr(line + 6, ':');
  if (!colon) return;
  bool rbn = rbnFeed;
  for (const char* q = line + 6; q < colon; q++) if (q[0] == '-' && q[1] == '#') rbn = true;   // skimmer
  char* end;
  double khz = strtod(colon + 1, &end);
  if (khz < 100 || end == colon + 1) return;
  while (*end == ' ') end++;
  char call[12];
  int k = 0;
  while (*end && *end != ' ' && k < 11) call[k++] = *end++;
  call[k] = 0;
  if (k < 3) return;
  if (myCall[0] && !strcasecmp(call, myCall)) {      // someone spotted us
    const char* db = strstr(end, " dB");
    int snr = -99;
    if (db) { const char* q = db; while (q > end && q[-1] == ' ') q--; while (q > end && (isdigit(q[-1]) || q[-1] == '-')) q--; snr = atoi(q); }
    char spotter[16];
    int sl = 0;
    for (const char* q = line + 6; q < colon && sl < 15; q++) if (*q != ' ') spotter[sl++] = *q;
    spotter[sl] = 0;
    rbnHeardMe(spotter, khz, snr);
    return;
  }
  // RBN: "CW    24 dB  28 WPM  CQ"; cluster: free comment
  while (*end == ' ') end++;
  const char* cmt = end;                             // the whole comment, for "UP 2" and "QSX ..."
  char mode[6] = "", info[12] = "";
  if (rbn) {
    int m = 0;
    while (end[m] && end[m] != ' ' && m < 5) { mode[m] = end[m]; m++; }
    mode[m] = 0;
    const char* db = strstr(end, " dB");
    if (db) {
      const char* q = db;
      while (q > end && (isdigit(q[-1]) || q[-1] == '-')) q--;
      snprintf(info, sizeof info, "%d dB", atoi(q));
    }
  } else {
    int m = 0;
    while (end[m] && m < 11 && !(end[m] == ' ' && end[m + 1] == ' ')) { info[m] = end[m]; m++; }
    info[m] = 0;
    if (!strncasecmp(info, "FT8", 3) || !strncasecmp(info, "FT4", 3) || !strncasecmp(info, "CW", 2)) {
      int k2 = 0;
      while (info[k2] && info[k2] != ' ' && k2 < 5) { mode[k2] = toupper(info[k2]); k2++; }
      mode[k2] = 0;
    }
  }
  uint32_t hz = (uint32_t)(khz * 1000 + 0.5);
  spotAdd(hz, call, rbn ? SP_RBN : SP_CLUSTER, rbn ? 600000 : 900000, mode, info, rbn ? 0 : splitFromComment(cmt, hz));
}

bool containsNoCase(const char* s, const char* w) {
  for (; *s; s++) {
    int i = 0;
    while (w[i] && tolower((unsigned char)s[i]) == w[i]) i++;
    if (!w[i]) return true;
  }
  return false;
}

void spotTask(void*) {
  WiFiClient cl;
  uint32_t lastPota = 0, nextTry = 0, connAt = 0;
  bool loggedIn = false, online = false;
  char line[200];
  int ln = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(20));
    if (otaState == OTA_RUNNING) { if (online) { cl.stop(); online = false; } continue; }   // updating
    if (WiFi.status() != WL_CONNECTED) { if (online) { cl.stop(); online = false; } continue; }
    otaPollCheck();
    if (spotRestart) {
      spotRestart = false;
      if (online) { cl.stop(); online = false; }
      if (!S.pota) spotsClear(SP_POTA);
      if (!S.cluster) { spotsClear(SP_CLUSTER); spotsClear(SP_RBN); }
      lastPota = 0;
      nextTry = millis();
      setSpotStatus(S.pota || S.cluster ? "spots: starting" : "spots off");
    }
    // POTA once a minute, and soon after a band change
    if (S.pota && rig.freq) {
      bool moved = potaDial && labs((long)rig.freq - (long)potaDial) > 300000;
      uint32_t every = LOWMEM_BOARD ? 120000 : 60000;
      if (!lastPota || millis() - lastPota > every || (moved && millis() - lastPota > 10000)) {
        lastPota = millis();
        potaDial = rig.freq;
        potaPoll();
      }
    }
    // PSK Reporter: when asked, and every 5 minutes while the map is open
    bool autoHeard = screen == SCR_HEARD && heardAt && millis() - heardAt > PSKR_MIN_GAP;
    if (heardWant || autoHeard) {
      if (!heardAt || millis() - heardAt >= PSKR_MIN_GAP) {
        heardWant = false;
        heardAt = millis();
        if (!pskrPoll()) heardAt = millis() - PSKR_MIN_GAP + 30000;   // failed: allow a retry in 30 s
      } else if (heardWant) {
        heardWant = false;
        char t[64];
        snprintf(t, sizeof t, "PSK Reporter allows one query per 5 min: %d s to go",
                 (int)((PSKR_MIN_GAP - (millis() - heardAt)) / 1000));
        setHeardStatus(t);
      }
    }
    // solar and band conditions: every 30 minutes, or when asked
    if (S.solar && (solarWant || !solarAt || millis() - solarAt > 1800000UL) &&
        (int32_t)(millis() - solarRetry) >= 0) {
      solarWant = false;
      if (solarFetch()) solarAt = millis();
      else solarRetry = millis() + 300000;        // failed: try again in 5 minutes
      solarDirty = true;
    }
    String hp = clusterHostPort();
    if (!S.cluster || !hp.length()) { if (online) { cl.stop(); online = false; } continue; }
    if (!myCall[0]) { setSpotStatus("cluster: waiting for your callsign from jeSDR"); continue; }
    if (!online || !cl.connected()) {
      if (online) { cl.stop(); online = false; setSpotStatus("cluster: disconnected, retrying"); nextTry = millis() + 20000; }
      if ((int32_t)(millis() - nextTry) < 0) continue;
      int c = hp.lastIndexOf(':');
      String host = c > 0 ? hp.substring(0, c) : hp;
      int port = c > 0 ? hp.substring(c + 1).toInt() : 23;
      char t[64];
      if (!cl.connect(host.c_str(), port, 5000)) {
        snprintf(t, sizeof t, "cluster: can't reach %s", host.c_str());
        setSpotStatus(t);
        nextTry = millis() + 60000;
        continue;
      }
      online = true;
      loggedIn = false;
      connAt = millis();
      ln = 0;
      snprintf(t, sizeof t, "cluster: logging in to %s", host.c_str());
      setSpotStatus(t);
    }
    bool rbnFeed = S.cluster == 2 || S.cluster == 3;
    while (cl.available()) {
      char ch = cl.read();
      if (ch == '\r') continue;
      if (ch == '\n') { line[ln] = 0; clusterLine(line, rbnFeed); ln = 0; continue; }
      if (ln < (int)sizeof line - 1) line[ln++] = ch;
      if (!loggedIn && (ch == ':' || ch == '>')) {     // "login:", "Please enter your call:"
        line[ln] = 0;
        if (containsNoCase(line, "call") || containsNoCase(line, "login")) {
          cl.printf("%s\r\n", myCall);
          loggedIn = true;
          char t[64];
          snprintf(t, sizeof t, "cluster: %s, logged in as %s", CLUSTER_NAME[S.cluster], myCall);
          setSpotStatus(t);
        }
      }
    }
    if (!loggedIn && millis() - connAt > 6000) {      // no prompt seen: send the call anyway
      cl.printf("%s\r\n", myCall);
      loggedIn = true;
    }
  }
}

// ---- who heard me: PSK Reporter reception reports and RBN skimmers hearing our call ----
const int HEARD_MAX = 100, RBN_HEARD_MAX = 16;
HeardRx heard[HEARD_MAX];
volatile int heardN = 0;
HeardRx rbnHeard[RBN_HEARD_MAX];
int rbnHeardN = 0;
portMUX_TYPE heardMux = portMUX_INITIALIZER_UNLOCKED;
char heardStatus[64] = "tap Update to ask PSK Reporter";
volatile bool heardWant = false, heardDirty = false;
uint32_t heardAt = 0;                         // last PSK Reporter query, millis()

void setHeardStatus(const char* t) {
  strncpy(heardStatus, t, sizeof heardStatus - 1);
  heardStatus[sizeof heardStatus - 1] = 0;
  heardDirty = true;
}

// an RBN skimmer reported our own call (from the RBN feed of the spot cluster)
void rbnHeardMe(const char* skimmer, double khz, int snr) {
  char call[12];
  int k = 0;
  for (const char* p = skimmer; *p && *p != '-' && *p != ':' && k < 11; p++) call[k++] = *p;
  call[k] = 0;
  portENTER_CRITICAL(&heardMux);
  int slot = -1;
  for (int i = 0; i < rbnHeardN; i++) if (!strcmp(rbnHeard[i].call, call)) slot = i;
  if (slot < 0) {
    if (rbnHeardN < RBN_HEARD_MAX) slot = rbnHeardN++;
    else { slot = 0; for (int i = 1; i < rbnHeardN; i++) if (rbnHeard[i].ms < rbnHeard[slot].ms) slot = i; }
  }
  HeardRx& h = rbnHeard[slot];
  strcpy(h.call, call);
  h.lat = h.lon = NAN;
  h.snr = snr;
  h.hz = (uint32_t)(khz * 1000 + 0.5);
  h.ms = millis();
  strcpy(h.mode, "CW");
  portEXIT_CRITICAL(&heardMux);
  heardDirty = true;
}

// PSK Reporter: who received our call sign in the last 30 minutes (streamed XML)
bool pskrPoll() {
  if (!myCall[0]) { setHeardStatus("waiting for your call sign from jeSDR"); return false; }
  if (lowMem()) return pskrFetch();
  if (!tlsBegin("PSK Reporter")) { setHeardStatus("not enough free memory right now, retrying"); return false; }
  bool ok = pskrFetch();
  tlsEnd();
  return ok;
}

bool pskrFetch() {
  setHeardStatus("asking PSK Reporter...");
  WiFiClient plain;
  WiFiClientSecure sec;
  sec.setInsecure();
  bool tls = !lowMem();
  Client& c = tls ? (Client&)sec : (Client&)plain;
  c.setTimeout(10);
  if (!c.connect("retrieve.pskreporter.info", tls ? 443 : 80)) { setHeardStatus("can't reach PSK Reporter"); return false; }
  char req[256];
  snprintf(req, sizeof req,
           "GET /query?senderCallsign=%s&flowStartSeconds=-1800&rronly=1&noactive=1&appcontact=jeSDR-Companion-Display HTTP/1.0\r\n"
           "Host: retrieve.pskreporter.info\r\nUser-Agent: jeSDR-Companion-Display\r\nConnection: close\r\n\r\n", myCall);
  c.print(req);
  int st = httpHeaders(c, millis(), 10000);
  if (st != 200) {
    c.stop();
    char t[64];
    if (!tls && st >= 300 && st < 400) snprintf(t, sizeof t, "PSK Reporter needs HTTPS, which this board can't fit");
    else snprintf(t, sizeof t, "PSK Reporter answered %d", st);
    setHeardStatus(t);
    return false;
  }
  HeardRx* tmp = (HeardRx*)malloc(HEARD_MAX * sizeof(HeardRx));   // only while fetching
  if (!tmp) { c.stop(); setHeardStatus("not enough free memory right now"); return false; }
  int n = 0;
  uint32_t t0 = millis();
  // tiny attribute scanner: <receptionReport name="value" ... />
  char tag[20], name[24], val[24];
  int tl = 0, nl = 0, vl = 0, state = 0;    // 0 text, 1 tag name, 2 attr name, 3 attr value
  bool inReport = false, quoted = false;
  HeardRx cur;
  char loc[8] = "";
  int body = 2;                              // headers already read
  while (millis() - t0 < 20000) {
    if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    char ch = c.read();
    if (body < 2) { if (ch == '\n') body++; else if (ch != '\r') body = 0; continue; }   // skip headers
    switch (state) {
      case 0:
        if (ch == '<') { state = 1; tl = 0; }
        break;
      case 1:
        if (ch == ' ' || ch == '/' || ch == '>') {
          tag[tl] = 0;
          inReport = !strcmp(tag, "receptionReport");
          if (inReport) { memset(&cur, 0, sizeof cur); cur.lat = cur.lon = NAN; cur.snr = -99; loc[0] = 0; }
          state = ch == ' ' ? 2 : 0;
          nl = 0;
        } else if (tl < (int)sizeof tag - 1) tag[tl++] = ch;
        break;
      case 2:
        if (ch == '=') { name[nl] = 0; state = 3; vl = 0; quoted = false; }
        else if (ch == '>') {                     // end of the tag
          if (inReport && cur.call[0] && n < HEARD_MAX) {
            double la, lo;
            if (gridToLatLon(loc, la, lo)) { cur.lat = la; cur.lon = lo; }
            bool dup = false;
            for (int i = 0; i < n && !dup; i++)
              if (!strcmp(tmp[i].call, cur.call)) { dup = true; if (cur.snr > tmp[i].snr) tmp[i].snr = cur.snr; }
            if (!dup) { cur.ms = millis(); tmp[n++] = cur; }
          }
          inReport = false;
          state = 0;
        } else if (ch != ' ' && ch != '/' && nl < (int)sizeof name - 1) name[nl++] = ch;
        break;
      case 3:
        if (!quoted) { if (ch == '"') quoted = true; break; }
        if (ch == '"') {
          val[vl] = 0;
          if (inReport) {
            if (!strcmp(name, "receiverCallsign")) { strncpy(cur.call, val, 11); cur.call[11] = 0; }
            else if (!strcmp(name, "receiverLocator")) { strncpy(loc, val, 7); loc[7] = 0; }
            else if (!strcmp(name, "sNR")) cur.snr = atoi(val);
            else if (!strcmp(name, "frequency")) cur.hz = strtoul(val, nullptr, 10);
            else if (!strcmp(name, "mode")) { strncpy(cur.mode, val, 5); cur.mode[5] = 0; }
          }
          state = 2;
          nl = 0;
        } else if (vl < (int)sizeof val - 1) val[vl++] = ch;
        break;
    }
  }
  c.stop();
  portENTER_CRITICAL(&heardMux);
  memcpy(heard, tmp, n * sizeof(HeardRx));
  heardN = n;
  portEXIT_CRITICAL(&heardMux);
  free(tmp);
  char t[64];
  if (n) snprintf(t, sizeof t, "PSK Reporter: %d station%s, last 30 min", n, n == 1 ? "" : "s");
  else snprintf(t, sizeof t, "PSK Reporter: nobody in the last 30 min");
  setHeardStatus(t);
  return true;
}

// labels drawn on the spectrum this frame, for tap-to-tune
struct SpotHit { int16_t x0, x1, y0, y1; uint32_t hz, txHz; };
SpotHit spotHits[24];
int spotHitN = 0;

void drawSpots(int W, int sh, float pxHz) {
  spotHitN = 0;
  if ((!S.pota && !S.cluster) || !rig.freq) return;
  Spot* snap = spotScratch;
  int n = spotSnapshot(snap);
  if (!n) return;
  for (int i = 1; i < n; i++) {               // sort by frequency
    Spot t = snap[i];
    int j = i - 1;
    while (j >= 0 && snap[j].hz > t.hz) { snap[j + 1] = snap[j]; j--; }
    snap[j + 1] = t;
  }
  const int rowH = 9, y0 = 10;
  int rows = constrain((sh - (sh >= 40 ? 26 : 16)) / rowH, 1, 4);   // stay above the band-plan strip
  int rowEnd[4] = {-99, -99, -99, -99};
  uint32_t now = millis();
  sprScope.setTextDatum(TL_DATUM);
  for (int i = 0; i < n; i++) {
    const Spot& sp = snap[i];
    int x = W / 2 + (int)(((double)sp.hz - (double)rig.freq) / pxHz);
    if (x < 0 || x >= W) continue;
    bool old = now - sp.ms > sp.life / 2;
    uint16_t c = th(sp.src == SP_POTA ? (old ? rgb(40, 120, 70) : rgb(90, 225, 125))
                  : sp.src == SP_CLUSTER ? (old ? rgb(50, 105, 140) : rgb(110, 205, 255))
                                         : (old ? rgb(95, 100, 110) : rgb(200, 205, 215)));
    int tw = strlen(sp.call) * 6;
    int lx = x + 2;
    if (lx + tw > W) lx = x - 1 - tw;        // flip to the left at the right edge
    int r = 0;
    while (r < rows && rowEnd[r] >= lx - 3) r++;
    int y = y0 + (r < rows ? r : rows - 1) * rowH;
    sprScope.drawFastVLine(x, y, rowH - 1, c);
    if (r >= rows) continue;                  // no room for the call: tick only
    sprScope.setTextColor(c);
    sprScope.drawString(sp.call, lx, y, 1);
    rowEnd[r] = max(lx + tw, x);
    if (spotHitN < 24) spotHits[spotHitN++] = {(int16_t)min(lx, x), (int16_t)max(lx + tw, x), (int16_t)y,
                                               (int16_t)(y + rowH), sp.hz, sp.txHz};
  }
}

// a tap on or near a spot label tunes to the spot exactly
// ---- Split from a cluster spot ----------------------------------------------------------
// "UP 2", "UP2", "up 5-10" (the first number), "DN 1" / "DOWN 1": kHz from the DX's frequency.
// "QSX 14025.5", "LSN 14.195", "LISTENING 7165": where the DX listens, in kHz or MHz.
// Anything that lands more than 200 kHz away is ignored.
uint32_t splitFromComment(const char* c, uint32_t hz) {
  for (const char* p = c; *p; p++) {
    if (p != c && isalnum((unsigned char)p[-1])) continue;          // word starts only
    int sign = 0, absolute = 0, wl = 0;
    if (!strncasecmp(p, "UP", 2)) { sign = 1; wl = 2; }
    else if (!strncasecmp(p, "DOWN", 4)) { sign = -1; wl = 4; }
    else if (!strncasecmp(p, "DN", 2)) { sign = -1; wl = 2; }
    else if (!strncasecmp(p, "QSX", 3)) { absolute = 1; wl = 3; }
    else if (!strncasecmp(p, "LSN", 3)) { absolute = 1; wl = 3; }
    else if (!strncasecmp(p, "LISTENING", 9)) { absolute = 1; wl = 9; }
    else continue;
    const char* q = p + wl;
    if (isalpha((unsigned char)*q)) continue;                        // "UPDATE", "DNX"...
    while (*q == ' ' || *q == ':') q++;
    if (!isdigit((unsigned char)*q)) continue;
    double v = atof(q);
    int64_t tx;
    if (sign) {
      if (v <= 0 || v > 100) continue;
      tx = (int64_t)hz + sign * (int64_t)(v * 1000 + 0.5);
    } else if (absolute) {
      if (v >= 1000) tx = (int64_t)(v * 1000 + 0.5);                // kHz
      else if (v >= 1.8 && v < 60) tx = (int64_t)(v * 1e6 + 0.5);    // MHz
      else continue;
    } else continue;
    if (tx <= 0 || llabs(tx - (int64_t)hz) > 200000 || tx == hz) continue;
    return (uint32_t)tx;
  }
  return 0;
}

uint32_t splitTxHz = 0;          // transmit frequency we set from a spot (0 = none)
bool splitFromSpot = false;

// Tune to a spot; when the DX listens elsewhere, turn split on with the transmitter there.
// A spot without a split turns off a split that an earlier spot turned on.
void tuneToSpot(uint32_t hz, uint32_t txHz) {
  if (locked) return;
  setFreq(hz);
  if (txHz) {
    char cmd[32];
    rigSet("S 1 VFOB");
    snprintf(cmd, sizeof cmd, "I %lu", (unsigned long)txHz);
    if (!rigSet(cmd) && tciUp) {                  // no set_split_freq: set VFO B over TCI instead
      snprintf(cmd, sizeof cmd, "vfo:0,1,%lu;", (unsigned long)txHz);
      tciQueue(cmd);
      tciQueue("split_enable:0,true;");
    }
    CTL[C_SPLIT].on = CTL[C_SPLIT].known = true;
    splitTxHz = txHz;
    splitFromSpot = true;
    dSub = dCtl = true;
  } else if (splitFromSpot && CTL[C_SPLIT].on) {
    rigSet("S 0 VFOA");
    if (tciUp) tciQueue("split_enable:0,false;");
    CTL[C_SPLIT].on = false;
    splitTxHz = 0;
    splitFromSpot = false;
    dSub = dCtl = true;
  }
}

bool spotTap(int x, int y) {
  for (int i = 0; i < spotHitN; i++) {
    const SpotHit& h = spotHits[i];
    if (x >= h.x0 - 4 && x <= h.x1 + 4 && y >= h.y0 - 4 && y <= h.y1 + 3) { tuneToSpot(h.hz, h.txHz); return true; }
  }
  return false;
}

void demoSpots() {
  const struct { uint32_t hz; const char* call; uint8_t src; const char* mode; const char* info; } D[] = {
    {14061000, "DG8WA", SP_POTA, "CW", "DE-0603"}, {14065500, "JA1QRZ", SP_RBN, "CW", "21 dB"},
    {14067200, "VK2DEF", SP_CLUSTER, "", "CQ DX"}, {14075800, "K4SWL", SP_POTA, "FT8", "US-2843"},
    {14070400, "EA8ZZ", SP_RBN, "CW", "12 dB"}, {14078300, "W9XYZ", SP_CLUSTER, "FT8", "FT8 -12dB"},
    {14244000, "N0POT", SP_POTA, "SSB", "US-1234"}, {14025500, "VP8XYZ", SP_CLUSTER, "CW", "UP 1"}};
  for (auto& d : D) spotAdd(d.hz, d.call, d.src, 3600000, d.mode, d.info, d.src == SP_CLUSTER ? splitFromComment(d.info, d.hz) : 0);
}

// ============================================================================
// Spectrum extras: peak hold, waterfall levels, band plan; FT8 distance and bearing
// ============================================================================
const uint8_t PEAK_S[] = {0, 1, 2, 3, 5};             // peak hold time, seconds (0 = off)
const int8_t WF_BLACK[] = {-6, -3, 0, 3, 6, 9};       // dB added to the waterfall's black point
const uint8_t WF_CONTRAST[] = {60, 45, 32, 22};       // dB from black to full color
const char* const WF_CON_NAME[] = {"Low", "Normal", "High", "Max"};

// Simplified IARU band plans: CW, narrow-band digital and phone/all-mode segments.
// A guide only: national rules come first. Frequencies in Hz.
enum { BP_NONE = 0, BP_CW, BP_DIG, BP_PH };
const BpSeg BP_R1[] = {
  {1810000, 1838000, BP_CW}, {1838000, 1843000, BP_DIG}, {1843000, 2000000, BP_PH},
  {3500000, 3570000, BP_CW}, {3570000, 3600000, BP_DIG}, {3600000, 3800000, BP_PH},
  {5351500, 5354000, BP_CW}, {5354000, 5366000, BP_PH}, {5366000, 5366500, BP_DIG},
  {7000000, 7040000, BP_CW}, {7040000, 7060000, BP_DIG}, {7060000, 7200000, BP_PH},
  {10100000, 10130000, BP_CW}, {10130000, 10150000, BP_DIG},
  {14000000, 14070000, BP_CW}, {14070000, 14112000, BP_DIG}, {14112000, 14350000, BP_PH},
  {18068000, 18095000, BP_CW}, {18095000, 18120000, BP_DIG}, {18120000, 18168000, BP_PH},
  {21000000, 21070000, BP_CW}, {21070000, 21151000, BP_DIG}, {21151000, 21450000, BP_PH},
  {24890000, 24915000, BP_CW}, {24915000, 24940000, BP_DIG}, {24940000, 24990000, BP_PH},
  {28000000, 28070000, BP_CW}, {28070000, 28320000, BP_DIG}, {28320000, 29700000, BP_PH},
  {50000000, 50100000, BP_CW}, {50100000, 50300000, BP_PH}, {50300000, 50400000, BP_DIG}, {50400000, 52000000, BP_PH},
  {0, 0, 0}};
const BpSeg BP_R2[] = {
  {1800000, 1840000, BP_CW}, {1840000, 1850000, BP_DIG}, {1850000, 2000000, BP_PH},
  {3500000, 3570000, BP_CW}, {3570000, 3600000, BP_DIG}, {3600000, 4000000, BP_PH},
  {5330500, 5406400, BP_PH},
  {7000000, 7040000, BP_CW}, {7040000, 7060000, BP_DIG}, {7060000, 7300000, BP_PH},
  {10100000, 10130000, BP_CW}, {10130000, 10150000, BP_DIG},
  {14000000, 14070000, BP_CW}, {14070000, 14112000, BP_DIG}, {14112000, 14350000, BP_PH},
  {18068000, 18095000, BP_CW}, {18095000, 18120000, BP_DIG}, {18120000, 18168000, BP_PH},
  {21000000, 21070000, BP_CW}, {21070000, 21150000, BP_DIG}, {21150000, 21450000, BP_PH},
  {24890000, 24915000, BP_CW}, {24915000, 24940000, BP_DIG}, {24940000, 24990000, BP_PH},
  {28000000, 28070000, BP_CW}, {28070000, 28300000, BP_DIG}, {28300000, 29700000, BP_PH},
  {50000000, 50100000, BP_CW}, {50100000, 50300000, BP_PH}, {50300000, 50400000, BP_DIG}, {50400000, 54000000, BP_PH},
  {0, 0, 0}};
const BpSeg BP_R3[] = {
  {1800000, 1830000, BP_CW}, {1830000, 1840000, BP_DIG}, {1840000, 2000000, BP_PH},
  {3500000, 3535000, BP_CW}, {3535000, 3900000, BP_PH},
  {7000000, 7030000, BP_CW}, {7030000, 7040000, BP_DIG}, {7040000, 7300000, BP_PH},
  {10100000, 10130000, BP_CW}, {10130000, 10150000, BP_DIG},
  {14000000, 14070000, BP_CW}, {14070000, 14112000, BP_DIG}, {14112000, 14350000, BP_PH},
  {18068000, 18095000, BP_CW}, {18095000, 18120000, BP_DIG}, {18120000, 18168000, BP_PH},
  {21000000, 21070000, BP_CW}, {21070000, 21150000, BP_DIG}, {21150000, 21450000, BP_PH},
  {24890000, 24915000, BP_CW}, {24915000, 24940000, BP_DIG}, {24940000, 24990000, BP_PH},
  {28000000, 28070000, BP_CW}, {28070000, 28300000, BP_DIG}, {28300000, 29700000, BP_PH},
  {50000000, 50100000, BP_CW}, {50100000, 50500000, BP_PH}, {50500000, 54000000, BP_PH},
  {0, 0, 0}};
// FT8 / FT4 dial frequencies; their signals sit 0..3 kHz above the dial (USB)
const uint32_t FT8_DIALS[] = {1840000, 3573000, 5357000, 7074000, 10136000, 14074000, 18100000, 21074000,
                              24915000, 28074000, 50313000};
const uint32_t FT4_DIALS[] = {3575000, 7047500, 10140000, 14080000, 18104000, 21140000, 24919000, 28180000, 50318000};

// Maidenhead locator -> latitude / longitude of the square's center (4 or 6 characters)
bool gridToLatLon(const char* g, double& lat, double& lon) {
  int n = strlen(g);
  if (n < 4) return false;
  char a = toupper(g[0]), b = toupper(g[1]);
  if (a < 'A' || a > 'R' || b < 'A' || b > 'R' || !isdigit(g[2]) || !isdigit(g[3])) return false;
  lon = (a - 'A') * 20.0 - 180.0 + (g[2] - '0') * 2.0;
  lat = (b - 'A') * 10.0 - 90.0 + (g[3] - '0') * 1.0;
  if (n >= 6 && isalpha(g[4]) && isalpha(g[5])) {
    lon += (toupper(g[4]) - 'A') * (2.0 / 24) + 1.0 / 24;
    lat += (toupper(g[5]) - 'A') * (1.0 / 24) + 0.5 / 24;
  } else {
    lon += 1.0;
    lat += 0.5;
  }
  return true;
}

// IARU region from our own grid: 1 Europe/Africa/Middle East/Russia, 2 Americas, 3 Asia-Pacific
int regionFromGrid(const char* g) {
  double lat, lon;
  if (!gridToLatLon(g, lat, lon)) return 2;
  if (lon < -25) return 2;
  if (lon < 60 || lat > 40) return 1;
  return 3;
}

int bandPlanRegion() {
  if (S.bandPlan == 0) return 0;
  if (S.bandPlan == 1) return regionFromGrid(myGrid);
  return S.bandPlan - 1;
}

uint8_t bandPlanKind(const BpSeg* t, double hz) {
  for (; t->hi; t++) if (hz >= t->lo && hz < t->hi) return t->kind;
  return BP_NONE;
}

// thin colored strip along the bottom of the spectrum, plus FT8/FT4 sub-band brackets
void drawBandPlan(int W, int sh, float pxHz) {
  int reg = bandPlanRegion();
  if (!reg || rig.freq == 0) return;
  const BpSeg* t = reg == 1 ? BP_R1 : (reg == 2 ? BP_R2 : BP_R3);
  static const uint16_t COL[4] = {rgb(70, 22, 22), rgb(50, 120, 220), rgb(220, 155, 30), rgb(55, 160, 75)};
  const int y = sh - 4;
  int runX = 0;
  uint8_t runK = 255;
  for (int x = 0; x <= W; x++) {
    uint8_t k = x < W ? bandPlanKind(t, (double)rig.freq + (x - W / 2) * (double)pxHz) : 254;
    if (k != runK) {
      if (runK < 4 && x > runX) sprScope.fillRect(runX, y, x - runX, 3, th(COL[runK]));
      runK = k;
      runX = x;
    }
  }
  sprScope.setTextDatum(BL_DATUM);
  for (int m = 0; m < 2; m++) {
    const uint32_t* d = m ? FT4_DIALS : FT8_DIALS;
    int n = m ? sizeof FT4_DIALS / sizeof FT4_DIALS[0] : sizeof FT8_DIALS / sizeof FT8_DIALS[0];
    for (int i = 0; i < n; i++) {
      int xa = W / 2 + (int)(((double)d[i] - (double)rig.freq) / pxHz);
      int xb = W / 2 + (int)(((double)d[i] + 3000 - (double)rig.freq) / pxHz);
      if (xb < 0 || xa >= W) continue;
      int a = max(xa, 0), b = min(xb, W - 1);
      uint16_t c = th(m ? rgb(200, 120, 230) : rgb(250, 210, 90));
      sprScope.drawFastHLine(a, y - 2, b - a + 1, c);
      if (xa >= 0) sprScope.drawFastVLine(xa, y - 4, 3, c);
      if (xb < W) sprScope.drawFastVLine(xb, y - 4, 3, c);
      if (b - a >= 20 && sh >= 40) {               // room for text under the spot labels
        sprScope.setTextColor(c);
        sprScope.drawString(m ? "FT4" : "FT8", a + 2, y - 4, 1);
      }
    }
  }
}

// ---- FT8 list: remember each station's grid so later messages show distance too ----
struct GridMemo { char call[12]; char grid[5]; };
GridMemo gridMemo[48];
int gridMemoHead = 0;

bool isGrid4(const char* t) {
  return strlen(t) == 4 && t[0] >= 'A' && t[0] <= 'R' && t[1] >= 'A' && t[1] <= 'R' &&
         isdigit(t[2]) && isdigit(t[3]) && strcmp(t, "RR73");
}

int splitWords(const char* msg, char w[][14], int maxw) {
  int n = 0;
  const char* p = msg;
  while (*p && n < maxw) {
    while (*p == ' ') p++;
    if (!*p) break;
    int k = 0;
    while (*p && *p != ' ') { if (k < 13) w[n][k++] = *p; p++; }
    w[n][k] = 0;
    n++;
  }
  return n;
}

// sending station's call and (if the message carries one) its grid
void ft8Sender(const char* msg, char* call, char* grid) {
  char w[6][14];
  int n = splitWords(msg, w, 6);
  call[0] = grid[0] = 0;
  if (n < 2) return;
  bool cq = !strcmp(w[0], "CQ");
  if (isGrid4(w[n - 1])) {
    strcpy(grid, w[n - 1]);
    strncpy(call, w[n - 2], 11);
  } else {
    strncpy(call, cq ? w[n - 1] : w[1], 11);
  }
  call[11] = 0;
  char* lt = strchr(call, '<');                     // hashed calls: <K1ABC>
  if (lt) { memmove(call, lt + 1, strlen(lt)); char* gt = strchr(call, '>'); if (gt) *gt = 0; }
}

void ft8Learn(const char* msg) {
  char call[12], grid[5];
  ft8Sender(msg, call, grid);
  if (!call[0] || !grid[0]) return;
  for (auto& m : gridMemo) if (!strcmp(m.call, call)) { strcpy(m.grid, grid); return; }
  strcpy(gridMemo[gridMemoHead].call, call);
  strcpy(gridMemo[gridMemoHead].grid, grid);
  gridMemoHead = (gridMemoHead + 1) % 48;
}

// distance and bearing from our grid to the sender; false if either grid is unknown
bool ft8DistBearing(const char* msg, int& dist, int& brg) {
  double la1, lo1, la2, lo2;
  if (!gridToLatLon(myGrid, la1, lo1)) return false;
  char call[12], grid[5];
  ft8Sender(msg, call, grid);
  if (!grid[0]) {
    if (!call[0]) return false;
    for (auto& m : gridMemo) if (!strcmp(m.call, call)) { strcpy(grid, m.grid); break; }
    if (!grid[0]) return false;
  }
  if (!gridToLatLon(grid, la2, lo2)) return false;
  const double R = 6371.0, d2r = M_PI / 180.0;
  double p1 = la1 * d2r, p2 = la2 * d2r, dl = (lo2 - lo1) * d2r;
  double a = sin((p2 - p1) / 2) * sin((p2 - p1) / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
  double km = 2 * R * atan2(sqrt(a), sqrt(1 - a));
  double b = atan2(sin(dl) * cos(p2), cos(p1) * sin(p2) - sin(p1) * cos(p2) * cos(dl)) / d2r;
  dist = (int)lround(S.miles ? km * 0.621371 : km);
  brg = ((int)lround(b) + 360) % 360;
  return true;
}

// ============================================================================
// Waterfall rendering (UI side, core 1)
// ============================================================================
float rowDb[HAL_MAXW];
float spec[HAL_MAXW];
float pkDb[HAL_MAXW];            // spectrum peak hold
uint32_t pkMs[HAL_MAXW];
float noiseFloor = -100;
bool wfStatsInit = false;
bool lastWfMode = false;

bool wfMode() {
  if (!S.wf) return false;
  if (DEMO_MODE) return true;
  return iqLastMs && millis() - iqLastMs < 3000;
}

void passbandHz(int& lo, int& hi) {
  int pb = rig.passband > 0 ? rig.passband : 2700;
  if (!strcmp(rig.mode, "USB") || !strncmp(rig.mode, "PKTUSB", 6) || !strcmp(rig.mode, "DIGU")) { lo = 0; hi = pb; }
  else if (!strcmp(rig.mode, "LSB") || !strncmp(rig.mode, "PKTLSB", 6) || !strcmp(rig.mode, "DIGL")) { lo = -pb; hi = 0; }
  else { lo = -pb / 2; hi = pb / 2; }
}

const int CW_STRIP_H = 12;
int cwStripH() { return cwOn ? CW_STRIP_H : 0; }

// decoded CW text along the bottom of the scope area
void drawCwStrip() {
  if (!cwOn) return;
  int h = CW_STRIP_H, y = L.scoH - h;
  sprScope.fillRect(0, y, L.W, h, C_PANEL);
  sprScope.drawFastHLine(0, y, L.W, C_EDGE);
  char lbl[16];
  bool lock = cwLocked;
  if (lock) snprintf(lbl, sizeof lbl, "CW %2dwpm", cwWpm());
  else snprintf(lbl, sizeof lbl, "CW  --  ");
  sprScope.setTextDatum(ML_DATUM);
  sprScope.setTextColor(lock ? C_AMBER : C_DIM);
  int lw = sprScope.drawString(lbl, 3, y + h / 2 + 1, 1) + 6;
  uint32_t total = cwOutCount;
  int n = min((int)((L.W - lw - 6) / 6), 63);
  if ((uint32_t)n > total) n = (int)total;
  char t[64];
  for (int k = 0; k < n; k++) t[k] = cwOut[(total - n + k) % sizeof(cwOut)];
  t[n] = 0;
  sprScope.setTextColor(C_TEXT);
  sprScope.drawString(t, 3 + lw, y + h / 2 + 1, 1);
}

void drawSpectrumPart() {
  const int W = L.W, sh = L.specH;
  float span = SPANS[S.spanIdx];
  float pxHz = span / W;
  sprScope.fillRect(0, 0, W, sh, C_BG);

  int lo, hi;
  passbandHz(lo, hi);
  int xa = W / 2 + (int)(lo / pxHz), xb = W / 2 + (int)(hi / pxHz);
  xa = constrain(xa, 0, W - 1); xb = constrain(xb, 0, W - 1);
  if (xb > xa) sprScope.fillRect(xa, 0, xb - xa, sh, C_PASS);

  float top = noiseFloor + 55, bot = noiseFloor - 8;
  int prevY = -1;
  for (int x = 0; x < W; x++) {
    if (isnan(spec[x])) { prevY = -1; continue; }
    int y = (sh - 1) - (int)((spec[x] - bot) * (sh - 1) / (top - bot));
    y = constrain(y, 0, sh - 1);
    sprScope.drawFastVLine(x, y, sh - y, C_SPECFIL);
    if (prevY >= 0) sprScope.drawLine(x - 1, prevY, x, y, C_ACCENT);
    else sprScope.drawPixel(x, y, C_ACCENT);
    prevY = y;
  }
  if (PEAK_S[S.peakIdx]) {                            // peak hold trace
    const uint16_t pc = th(rgb(235, 170, 60));
    int py0 = -1;
    for (int x = 0; x < W; x++) {
      if (isnan(pkDb[x])) { py0 = -1; continue; }
      int y = constrain((sh - 1) - (int)((pkDb[x] - bot) * (sh - 1) / (top - bot)), 0, sh - 1);
      if (py0 >= 0 && abs(y - py0) > 1) sprScope.drawLine(x - 1, py0, x, y, pc);
      else sprScope.drawPixel(x, y, pc);
      py0 = y;
    }
  }
  drawBandPlan(W, sh, pxHz);
  drawSpots(W, sh, pxHz);
  for (int y = 0; y < sh; y += 4) sprScope.drawFastVLine(W / 2, y, 2, rig.ptt ? C_RED : C_TEXT);

  char lbl[12];
  int halfK = (int)(span / 2000);
  sprScope.setTextColor(C_DIM);
  sprScope.setTextDatum(TL_DATUM);
  snprintf(lbl, sizeof lbl, "-%dk", halfK);
  sprScope.drawString(lbl, 2, 1, 1);
  sprScope.setTextDatum(TR_DATUM);
  snprintf(lbl, sizeof lbl, "+%dk", halfK);
  sprScope.drawString(lbl, W - 2, 1, 1);
  sprScope.drawFastHLine(0, sh - 1, W, C_GRID);

  // CW decoder: mark the tone it is following
  float tone = cwToneHz;
  if (cwOn && !isnan(tone)) {
    double center = ddsHz > 0 ? (double)ddsHz : (double)rig.freq;
    double trueHz = center + (S.inv ? -tone : tone);
    int tx = W / 2 + (int)((trueHz - (double)rig.freq) / pxHz);
    if (tx >= 3 && tx < W - 3) sprScope.fillTriangle(tx - 4, 0, tx + 4, 0, tx, 6, cwLocked ? C_AMBER : C_DIM);
  }
}

// new waterfall row in rowDb[] (dB per pixel, NAN = outside the IQ bandwidth)
void wfLine() {
  if (!sprScope.getBuffer()) return;          // memory lent out; it comes back shortly
  const int W = L.W;
  float sum = 0; int n = 0;
  for (int x = 0; x < W; x++) if (!isnan(rowDb[x])) { sum += rowDb[x]; n++; }
  if (n) {
    float mean = sum / n;
    noiseFloor = wfStatsInit ? noiseFloor * 0.92f + mean * 0.08f : mean;
  }
  for (int x = 0; x < W; x++) {
    if (isnan(rowDb[x])) spec[x] = NAN;
    else spec[x] = (wfStatsInit && !isnan(spec[x])) ? spec[x] * 0.55f + rowDb[x] * 0.45f : rowDb[x];
  }
  if (PEAK_S[S.peakIdx]) {
    uint32_t now = millis(), hold = PEAK_S[S.peakIdx] * 1000UL;
    for (int x = 0; x < W; x++) {
      if (isnan(spec[x])) { pkDb[x] = NAN; continue; }
      if (!wfStatsInit || isnan(pkDb[x]) || spec[x] >= pkDb[x]) { pkDb[x] = spec[x]; pkMs[x] = now; }
      else if (now - pkMs[x] > hold) pkDb[x] = max(spec[x], pkDb[x] - 1.5f);   // fall back gently
    }
  }
  wfStatsInit = true;
  if (screen != SCR_MAIN || !wfMode()) return;

  const int sh = L.specH, wh = L.scoH - sh;
  const float wfBlack = noiseFloor + 2 + WF_BLACK[S.wfBlk], wfRange = WF_CONTRAST[S.wfCon];
  sprScope.setScrollRect(0, sh, W, wh - cwStripH(), C_BG);
  sprScope.scroll(0, 1);
  for (int x = 0; x < W; x++) {
    uint16_t c = isnan(rowDb[x]) ? C_BG : heat((rowDb[x] - wfBlack) / wfRange);
    sprScope.drawPixel(x, sh, c);
  }
  drawSpectrumPart();
  drawCwStrip();
  if (panelCtl < 0) sprScope.pushSprite(0, L.scoY);
}

// convert the FFT power spectrum to one row of pixels around the dial
void fftToRow() {
  const int W = L.W;
  float binHz = (float)iqRate / FFT_N;
  float pxHz = (float)SPANS[S.spanIdx] / W;
  double center = ddsHz > 0 ? (double)ddsHz : (double)rig.freq;
  double dialOff = (double)rig.freq - center;
  for (int x = 0; x < W; x++) {
    float fLo = (float)(dialOff + (x - W / 2) * pxHz);
    float fHi = fLo + pxHz;
    if (S.inv) { float a = -fHi; fHi = -fLo; fLo = a; }
    int b0 = (int)floorf(fLo / binHz + 0.5f);
    int b1 = (int)floorf(fHi / binHz + 0.5f);
    if (b1 < b0) b1 = b0;
    float best = 0; bool any = false;
    for (int b = b0; b <= b1; b++) {
      if (b <= -FFT_N / 2 || b >= FFT_N / 2) continue;
      int idx = b < 0 ? b + FFT_N : b;
      if (!any || pwShared[idx] > best) best = pwShared[idx];
      any = true;
    }
    rowDb[x] = any ? 10.0f * log10f(best + 1e-20f) : NAN;
  }
  fftPending = false;
  wfLine();
}

// demo: a few drifting carriers and SSB signals on noise
// demo: a synthetic CW signal ("CQ CQ DE N0CALL K") at 20 WPM for the decoder
void demoCw() {
  static const char* text = "CQ CQ DE N0CALL N0CALL K   ";
  static int ci = 0, ei = 0, remain = 0;
  static bool keyed = false;
  static char elems[16];
  static int nel = 0;
  static uint32_t last = 0;
  if (!cwOn) return;
  cwToneHz = 600;                                   // pretend tone offset
  uint32_t now = millis();
  int blocks = (int)((now - last) / CW_BLOCK_MS);
  if (blocks <= 0) return;
  last += (uint32_t)(blocks * CW_BLOCK_MS);
  if (blocks > 40) blocks = 40;
  const int dit = 12;                               // 60 ms = 20 WPM
  for (int b = 0; b < blocks; b++) {
    if (remain <= 0) {
      if (ei >= nel) {                              // next character
        char c = text[ci++ % strlen(text)];
        nel = 0; ei = 0;
        if (c == ' ') { elems[nel++] = 'w'; }
        else for (const MorseEntry& m : MORSE) if (m.ch == c) { for (const char* q = m.code; *q; q++) { elems[nel++] = *q; elems[nel++] = 'g'; } elems[nel - 1] = 'c'; break; }
      }
      char e = elems[ei++];
      keyed = (e == '.' || e == '-');
      remain = e == '.' ? dit : e == '-' ? 3 * dit : e == 'g' ? dit : e == 'c' ? 3 * dit : 4 * dit;
    }
    remain--;
    float noise = (float)random(0, 100) / 100.0f;
    cwBlock(keyed ? 25.0f + noise : noise * 1.5f);
  }
}

void demoRow() {
  static float t = 0;
  t += 0.05f;
  const int W = L.W;
  float pxHz = (float)SPANS[S.spanIdx] / W;
  for (int x = 0; x < W; x++) {
    double absF = rig.freq + (x - W / 2) * (double)pxHz;
    long k = lround(absF / 3000.0);
    double cf = k * 3000.0 + ((k * 7919L) % 1200) - 600;
    float level = -110 + random(-40, 40) / 10.0f;
    float on = sinf(t * 0.7f + k);
    if (on > 0.15f) {
      double d = fabs(absF - cf);
      double bw = (k % 3 == 0) ? 1300.0 : 70.0;
      if (d < bw) level = max(level, (float)(-72 + 18 * on - (d / bw) * 10 + random(-30, 30) / 10.0f));
    }
    rowDb[x] = level;
  }
  wfLine();
}

// ============================================================================
// Main screen drawing
// ============================================================================
struct DigitBox { int16_t x0, x1; uint32_t place; };
DigitBox digits[10];
int nDigits = 0;

void drawButton(const Rect& r, const char* caption, const char* value) {
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, C_PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, C_ACCENT);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  tft.drawString(caption, r.x + r.w / 2, r.y + 3, 1);
  tft.setFreeFont(&FreeSansBold9pt7b);
  tft.setTextColor(C_TEXT);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(value, r.x + r.w / 2, r.y + r.h / 2 + 5);
  tft.setTextFont(1);
}

void drawHeader() {
  int b = bandIndex(rig.freq);
  drawButton(L.band, "BAND", b >= 0 ? BANDS[b].name : "--");
  drawButton(L.mode, "MODE", curMode());
  if (L.ptt.w) {                                   // push to talk: red while transmitting
    bool k = webAudioKeyed();
    uint16_t col = webAudioUp() ? C_RED : C_EDGE;
    tft.fillRoundRect(L.ptt.x, L.ptt.y, L.ptt.w, L.ptt.h, 6, k ? C_RED : C_PANEL);
    tft.drawRoundRect(L.ptt.x, L.ptt.y, L.ptt.w, L.ptt.h, 6, col);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(k ? C_TEXT : col, k ? C_RED : C_PANEL);
    tft.drawString(k ? "TX" : "PTT", L.ptt.x + L.ptt.w / 2, L.ptt.y + L.ptt.h / 2, 4);
  }
  // Draw into the sprite, or straight onto the screen on boards without PSRAM (and while a
  // sprite is missing). Directly, nothing is cleared first: the digits overwrite themselves
  // with their background, so the frequency doesn't flicker.
  bool spr = sprFreq.getBuffer() != nullptr;
  lgfx::LovyanGFX& g = spr ? (lgfx::LovyanGFX&)sprFreq : (lgfx::LovyanGFX&)tft;
  const int ox = spr ? 0 : L.freq.x, oy = spr ? 0 : L.freq.y;
  if (spr) g.fillRect(ox, oy, L.freq.w, L.freq.h, C_BG);
  char big[12], small[6];
  uint32_t f = rig.freq;
  snprintf(big, sizeof big, "%lu.%03lu", (unsigned long)(f / 1000000), (unsigned long)((f / 1000) % 1000));
  snprintf(small, sizeof small, ".%03lu", (unsigned long)(f % 1000));

  g.setFreeFont(&FreeSansBold18pt7b);
  int wb = g.textWidth(big);
  g.setFreeFont(&FreeSansBold12pt7b);
  int ws = g.textWidth(small);

  int x = L.portrait ? (L.freq.w - wb - ws) / 2 : L.freq.w - 6 - wb - ws;
  const int base = 30;
  uint16_t col = rig.ptt ? C_RED : (locked ? C_DIM : C_TEXT);

  int totalDigits = 3;
  for (const char* p = big; *p; p++) if (isdigit(*p)) totalDigits++;
  uint32_t place = 1;
  for (int i = 1; i < totalDigits; i++) place *= 10;

  nDigits = 0;
  const int x0 = x, xEnd = x + wb + ws;
  if (!spr) {
    if (x0 > 0) g.fillRect(ox, oy, x0, L.freq.h, C_BG);
    if (xEnd < L.freq.w) g.fillRect(ox + xEnd, oy, L.freq.w - xEnd, L.freq.h, C_BG);
    g.fillRect(ox + x0, oy + base + 3, xEnd - x0, 3, C_BG);   // the old step underline
    // the small digits' background is shorter than the big ones': clear above them
    g.fillRect(ox + x0 + wb, oy, ws, base - 15, C_BG);
  }
  g.setTextDatum(L_BASELINE);
  g.setTextColor(col, C_BG);
  const GFXfont* fonts[2] = {&FreeSansBold18pt7b, &FreeSansBold12pt7b};
  const char* parts[2] = {big, small};
  for (int part = 0; part < 2; part++) {
    g.setFreeFont(fonts[part]);
    for (const char* p = parts[part]; *p; p++) {
      char c[2] = {*p, 0};
      int w = g.textWidth(c);
      g.drawString(c, ox + x, oy + base);
      if (isdigit(*p)) {
        if (nDigits < 10) digits[nDigits++] = {(int16_t)x, (int16_t)(x + w), place};
        if (place == tuneStep) g.fillRect(ox + x + 1, oy + base + 3, w - 2, 3, C_ACCENT);
        place /= 10;
      }
      x += w;
    }
  }
  g.setTextFont(1);
  if (spr) sprFreq.pushSprite(L.freq.x, L.freq.y);
  else tft.setTextDatum(TL_DATUM);
}

void drawClock() {
  time_t now = time(nullptr);
  bool valid = now > 1700000000;
  struct tm u, l;
  char utc[12] = "--:--z", loc[20] = "local --:--";
  if (valid) {
    gmtime_r(&now, &u);
    localtime_r(&now, &l);
    snprintf(utc, sizeof utc, "%02d:%02dz", u.tm_hour, u.tm_min);
    snprintf(loc, sizeof loc, "local %02d:%02d", l.tm_hour, l.tm_min);
  }
  if (L.clock.w) {                               // portrait: clock block in the header
    const Rect& r = L.clock;
    tft.fillRect(r.x, r.y, r.w, r.h, C_BG);
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(C_TEXT, C_BG);
    tft.drawString(utc, r.x + r.w - 2, r.y + 1, 4);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(loc, r.x + r.w - 2, r.y + 26, 1);
  } else {                                       // landscape: right end of the status line
    int y = L.subY + L.subH / 2;
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(C_TEXT, C_BG);
    int w = tft.drawString(utc, L.W - 4, y, 2);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(loc + 6, L.W - 4 - w - 6, y, 2);   // "hh:mm" only
  }
}

int drawBadge(int x, int y, const char* txt, uint16_t col, int limit) {
  int w = textW(tft, txt, 1) + 8;
  if (x + w > limit) return x;
  tft.drawRoundRect(x, y - 6, w, 13, 3, col);
  tft.setTextColor(col, C_BG);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(txt, x + 4, y, 1);
  return x + w + 3;
}

void drawSub() {
  tft.fillRect(0, L.subY, L.W, L.subH, C_BG);
  tft.drawFastHLine(0, L.subY + L.subH - 1, L.W, C_GRID);
  int y = L.subY + L.subH / 2 - 1;
  int limit = L.clock.w ? L.W - 4 : L.W - 92;

  // link state
  uint16_t dot;
  const char* lbl;
  if (DEMO_MODE) { dot = C_AMBER; lbl = "DEMO"; }
  else if (rig.online) { dot = C_GREEN; lbl = wfMode() ? "IQ" : "LINK"; }
  else { dot = C_RED; lbl = WiFi.status() == WL_CONNECTED ? "NO RIG" : "NO WIFI"; }
  int x = 4;
  tft.fillCircle(x + 3, y, 3, dot);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  x += 10 + tft.drawString(lbl, x + 10, y, 1) + 6;

  // status badges (a TX guard warning comes first so it always fits)
  if (guardAt) x = drawBadge(x, y, guardMsg, C_RED, limit);
  if (otaState == OTA_AVAIL) x = drawBadge(x, y, "UPDATE", C_GREEN, limit);
  char b[20];
  snprintf(b, sizeof b, "STEP %s", stepShort(tuneStep).c_str());
  x = drawBadge(x, y, b, C_ACCENT, limit);
  if (CTL[C_SPLIT].on) {
    if (splitTxHz && rig.freq) {
      snprintf(b, sizeof b, "SPLIT %+.1f", ((double)splitTxHz - (double)rig.freq) / 1000.0);
      x = drawBadge(x, y, b, C_AMBER, limit);
    } else x = drawBadge(x, y, "SPLIT", C_AMBER, limit);
  }
  if (CTL[C_RIT].on) { snprintf(b, sizeof b, "RIT%+d", CTL[C_RIT].offset); x = drawBadge(x, y, b, C_AMBER, limit); }
  if (CTL[C_XIT].on) { snprintf(b, sizeof b, "XIT%+d", CTL[C_XIT].offset); x = drawBadge(x, y, b, C_AMBER, limit); }
  if (supplyOk) {                                  // the radio's supply, from its INA260
    float v = supplyV;
    snprintf(b, sizeof b, "%.1fV %.1fA", v, (float)supplyA);
    x = drawBadge(x, y, b, v < 11.5f ? C_RED : (v < 12.2f ? C_AMBER : C_DIM), limit);
  }
  if (CTL[C_NR].on)    x = drawBadge(x, y, "NR", C_GREEN, limit);
  if (CTL[C_NB].on)    x = drawBadge(x, y, "NB", C_GREEN, limit);
  if (CTL[C_NOTCH].on) x = drawBadge(x, y, "ANF", C_GREEN, limit);
  if (CTL[C_AGC].known) { snprintf(b, sizeof b, "AGC %s", agcName((int)CTL[C_AGC].value)); x = drawBadge(x, y, b, C_DIM, limit); }
  if (locked) x = drawBadge(x, y, "LOCK", C_AMBER, limit);
  if (S.audio && L.ptt.w) x = drawBadge(x, y, "AUDIO", webAudioPlaying() ? C_GREEN : C_AMBER, limit);
  if (S.solar) {                                  // last: it gives way to everything above
    SolarData sd;
    if (solarSnap(sd)) {
      snprintf(b, sizeof b, "SFI %d K%d", sd.sfi, sd.k);
      x = drawBadge(x, y, b, sd.k >= 5 ? C_RED : (sd.k >= 3 ? C_AMBER : C_DIM), limit);
    }
  }

  drawClock();
}

void drawMeter() {
  bool spr = sprMeter.getBuffer() != nullptr;  // straight to the screen while the sprite is lent
  lgfx::LovyanGFX& g = spr ? (lgfx::LovyanGFX&)sprMeter : (lgfx::LovyanGFX&)tft;
  const int oy = spr ? 0 : L.mtrY;
  if (spr) g.fillRect(0, oy, L.W, L.mtrH, C_BG);   // directly: every part overwrites itself
  const int barY = oy + 10, barH = L.mtrH - 14, BW = L.barW;

  g.setTextDatum(TC_DATUM);
  const int marks[] = {-48, -36, -24, -12, 0, 20, 40};
  const char* labels[] = {"1", "3", "5", "7", "9", "+20", "+40"};
  for (int i = 0; i < 7; i++) {
    int x = dbToX(marks[i], BAR_X, BW);
    int lx = (i == 6) ? x - 8 : x;
    g.setTextColor(marks[i] > 0 ? C_RED : C_DIM, C_BG);
    g.drawString(labels[i], lx, oy + 1, 1);
    g.drawFastVLine(x, barY - 2, 2, C_EDGE);
  }
  int fillTo;
  if (rig.ptt) {
    float w = rig.watts < 0 ? 0 : rig.watts;
    fillTo = BAR_X + (int)(constrain(w / TX_MAX_WATTS, 0.0f, 1.0f) * (BW - 1));
  } else {
    fillTo = rig.strengthOk ? dbToX(rig.strength, BAR_X, BW) : BAR_X;
  }
  int s9x = dbToX(0, BAR_X, BW);
  // the bar's frame, then lit segments with their gaps, then the unlit rest
  g.fillRect(BAR_X, barY, BW, 2, C_PANEL);
  g.fillRect(BAR_X, barY + barH - 2, BW, 2, C_PANEL);
  g.drawFastVLine(BAR_X, barY + 2, barH - 4, C_PANEL);
  int x = BAR_X + 1;
  for (; x < fillTo; x += 4) {
    uint16_t c = rig.ptt ? C_RED : (x < s9x ? C_ACCENT : C_RED);
    g.fillRect(x, barY + 2, 3, barH - 4, c);
    g.drawFastVLine(x + 3, barY + 2, barH - 4, C_PANEL);
  }
  if (x < BAR_X + BW) g.fillRect(x, barY + 2, BAR_X + BW - x, barH - 4, C_PANEL);

  if (!rig.ptt && rig.strengthOk) {
    if (rig.strength >= peakDb || millis() - peakAt > 1500) { peakDb = rig.strength; peakAt = millis(); }
    g.fillRect(dbToX(peakDb, BAR_X, BW), barY + 1, 2, barH - 2, C_TEXT);
  }

  g.setTextDatum(TL_DATUM);
  char line2[20];
  int rx = L.readX;
  g.setTextPadding(L.W - rx);                      // each readout wipes what it replaces
  if (rig.ptt) {
    char line1[16];
    if (rig.watts >= 0) snprintf(line1, sizeof line1, "TX %.0fW", rig.watts);
    else snprintf(line1, sizeof line1, "TX");
    g.setTextColor(C_RED, C_BG);
    g.drawString(line1, rx, oy, 2);
    if (rig.swr > 0) snprintf(line2, sizeof line2, "SWR %.1f", rig.swr);
    else snprintf(line2, sizeof line2, "SWR --");
    g.setTextColor(rig.swr > 2.0f ? C_AMBER : C_DIM, C_BG);
    g.drawString(line2, rx, oy + L.mtrH - 9, 1);
  } else if (rig.strengthOk) {
    g.setTextColor(C_TEXT, C_BG);
    g.drawString(sUnits(rig.strength), rx, oy, 2);
    snprintf(line2, sizeof line2, "%d dBm", rig.strength - 73);
    g.setTextColor(C_DIM, C_BG);
    g.drawString(line2, rx, oy + L.mtrH - 9, 1);
  } else {
    g.setTextColor(C_DIM, C_BG);
    g.drawString("S --", rx, oy, 2);
    g.drawString(strengthUnsupported ? "no meter" : "", rx, oy + L.mtrH - 9, 1);
  }
  g.setTextPadding(0);
  if (spr) sprMeter.pushSprite(0, L.mtrY);
}

void drawHistoryScope() {
  if (!sprScope.getBuffer()) return;
  const int W = L.W, H = L.scoH;
  sprScope.fillSprite(C_BG);
  sprScope.drawRect(0, 0, W, H, C_EDGE);

  const int mapX = 44, mapW = W - 88, mapY = 7, mapH = 6;
  int b = bandIndex(rig.freq);
  sprScope.setTextDatum(ML_DATUM);
  if (b >= 0) {
    const Band& B = BANDS[b];
    char lo[10], hi[10];
    snprintf(lo, sizeof lo, "%.3f", B.lo / 1e6);
    snprintf(hi, sizeof hi, "%.3f", B.hi / 1e6);
    sprScope.setTextColor(C_DIM);
    sprScope.drawString(lo, 4, mapY + mapH / 2, 1);
    sprScope.setTextDatum(MR_DATUM);
    sprScope.drawString(hi, W - 4, mapY + mapH / 2, 1);
    sprScope.fillRoundRect(mapX, mapY, mapW, mapH, 3, C_PANEL);
    sprScope.drawRoundRect(mapX, mapY, mapW, mapH, 3, C_EDGE);
    int dx = mapX + (long)(rig.freq - B.lo) * (mapW - 1) / (B.hi - B.lo);
    uint16_t mc = rig.ptt ? C_RED : C_ACCENT;
    sprScope.drawFastVLine(dx, mapY - 3, mapH + 6, mc);
    sprScope.fillTriangle(dx - 4, 1, dx + 4, 1, dx, 5, mc);
  } else {
    sprScope.setTextColor(C_AMBER);
    sprScope.drawString("OUTSIDE HAM BANDS", 4, mapY + mapH / 2, 1);
  }

  const int gTop = 18, gH = H - gTop - 2;
  auto dbToY = [&](int db) { return gTop + gH - 1 - (long)(constrain(db, DB_MIN, DB_MAX) - DB_MIN) * (gH - 1) / (DB_MAX - DB_MIN); };
  const int grid[] = {-36, -18, 0, 20};
  for (int g : grid) {
    int y = dbToY(g);
    for (int x = 1; x < W - 1; x += 4) sprScope.drawPixel(x, y, C_GRID);
  }
  for (int i = 0; i < W; i++) {
    int idx = (histHead - W + i + 2 * HIST) % HIST;
    int db = hist[idx];
    if (db <= DB_MIN) continue;
    int y = dbToY(db);
    uint16_t c = histTx[idx] ? C_TXBG : heat(0.25f + 0.75f * (float)(db - DB_MIN) / (DB_MAX - DB_MIN));
    sprScope.drawFastVLine(i, y, gTop + gH - y, c);
    sprScope.drawPixel(i, y, histTx[idx] ? C_RED : C_TEXT);
  }
  sprScope.setTextDatum(TL_DATUM);
  sprScope.setTextColor(C_DIM);
  sprScope.drawString("S9", 4, dbToY(0) - 9, 1);
  sprScope.drawString("+20", 4, dbToY(20) - 9, 1);
  sprScope.setTextDatum(TR_DATUM);
  char ttl[24];
  snprintf(ttl, sizeof ttl, "SIGNAL %d s", W / 5);
  sprScope.drawString(ttl, W - 6, gTop + 2, 1);

  if (!rig.online && !DEMO_MODE) {
    int bw = min(200, W - 20);
    int bx = (W - bw) / 2, by = H / 2 - 17;
    sprScope.fillRoundRect(bx, by, bw, 34, 6, C_PANEL);
    sprScope.drawRoundRect(bx, by, bw, 34, 6, C_RED);
    sprScope.setTextDatum(MC_DATUM);
    sprScope.setTextColor(C_TEXT);
    const char* msg = !wifiConfigured() ? "Tap SETUP for Wi-Fi"
                    : (WiFi.status() == WL_CONNECTED ? "Waiting for jeSDR" : "Connecting to Wi-Fi");
    sprScope.drawString(msg, W / 2, by + 10, 2);
    sprScope.setTextColor(C_DIM);
    sprScope.drawString(S.host + ":" + RIG_PORT, W / 2, by + 26, 1);
  } else if (S.wf && !DEMO_MODE) {
    sprScope.setTextDatum(BR_DATUM);
    sprScope.setTextColor(C_DIM);
    sprScope.drawString("waterfall: waiting for TCI IQ", W - 6, H - 4 - cwStripH(), 1);
  }
  drawCwStrip();
  sprScope.pushSprite(0, L.scoY);
}

void drawScope() {
  if (!sprScope.getBuffer()) return;
  if (wfMode()) {
    // the waterfall draws itself line by line; here we only reset the area
    sprScope.fillSprite(C_BG);
    drawSpectrumPart();
    drawCwStrip();
    sprScope.pushSprite(0, L.scoY);
  } else {
    drawHistoryScope();
  }
}

void drawTileBox(int i, int y, int h, const char* caption, uint16_t edge, uint16_t fill) {
  int x = 2 + i * (L.tileW + 2);
  tft.fillRoundRect(x, y, L.tileW, h, 5, fill);
  tft.drawRoundRect(x, y, L.tileW, h, 5, edge);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(C_DIM, fill);
  tft.drawString(caption, x + L.tileW / 2, y + 3, 1);
}

int tileCx(int i) { return 2 + i * (L.tileW + 2) + L.tileW / 2; }

void drawNav() {
  int y = L.tileY, h = L.tileH, cy = y + h / 2 + 4, cx;
  uint16_t arrow = locked ? C_DIM : C_TEXT;
  drawTileBox(0, y, h, "TUNE", C_EDGE, C_PANEL);
  cx = tileCx(0);
  tft.fillTriangle(cx - 7, cy, cx + 7, cy - 7, cx + 7, cy + 7, arrow);

  drawTileBox(1, y, h, "FREQ", C_EDGE, C_PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(locked ? C_DIM : C_ACCENT, C_PANEL);
  tft.drawString("123", tileCx(1), cy, 2);

  drawTileBox(2, y, h, "TUNE", C_EDGE, C_PANEL);
  cx = tileCx(2);
  tft.fillTriangle(cx + 7, cy, cx - 7, cy - 7, cx - 7, cy + 7, arrow);

  drawTileBox(3, y, h, "LOCK", locked ? C_AMBER : C_EDGE, C_PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(locked ? C_AMBER : C_DIM, C_PANEL);
  tft.drawString(locked ? "ON" : "OFF", tileCx(3), cy, 2);

  drawTileBox(4, y, h, "SETUP", C_EDGE, C_PANEL);
  cx = tileCx(4);
  for (int k = -1; k <= 1; k++) tft.fillRoundRect(cx - 9, cy + k * 5 - 1, 18, 3, 1, C_TEXT);
}

void drawCtlRow() {
  const Page& pg = curPages()[pageIdx];
  int y = L.ctlY, h = L.ctlH, cy = y + h / 2 + 4;
  for (int i = 0; i < 4; i++) {
    int id = pg.ids[i];
    int x = 2 + i * (L.tileW + 2);
    if (id < 0) {
      tft.fillRoundRect(x, y, L.tileW, h, 5, C_BG);
      tft.drawRoundRect(x, y, L.tileW, h, 5, C_GRID);
      continue;
    }
    bool sup = ctlSupported(id), act = ctlActive(id), sel = panelCtl == id;
    CtlKind k = CTL[id].kind;
    uint16_t onCol = (k == K_FUNC || k == K_TCIFUNC || k == K_LOCAL || k == K_ACTION) ? C_GREEN : C_AMBER;
    uint16_t fill = sel ? C_PASS : C_PANEL;
    uint16_t edge = sel ? C_ACCENT : (act ? onCol : C_EDGE);
    drawTileBox(i, y, h, CTL[id].label, edge, fill);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(!sup ? C_EDGE : (act ? onCol : C_TEXT), fill);
    tft.drawString(ctlValue(id, false), tileCx(i), cy, 2);
  }
  // page selector
  drawTileBox(4, y, h, "PAGE", C_ACCENT, C_PANEL);
  int cx = tileCx(4);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_ACCENT, C_PANEL);
  tft.drawString(pg.name, cx, cy - 2, 2);
  for (int k = 0; k < NPAGES; k++) {
    int dx = cx - (NPAGES - 1) * 4 + k * 8;
    if (k == pageIdx) tft.fillCircle(dx, y + h - 5, 2, C_ACCENT);
    else tft.drawCircle(dx, y + h - 5, 2, C_EDGE);
  }
}

// ----- adjust panel (opens over the scope area) -----
const int P_TITLE = 24;
int panelBtnH() { return L.portrait ? 44 : 32; }
int panelBtnCount(int id) { return CTL[id].kind == K_OFFSET ? 4 : 2; }

Rect panelBar() {
  int avail = L.scoH - P_TITLE - panelBtnH() - 8;
  int bh = min(avail, 24);
  int y = L.scoY + P_TITLE + (avail - bh) / 2 + 1;
  Rect r = {8, (int16_t)y, (int16_t)(L.W - 16), (int16_t)bh};
  return r;
}

Rect panelBtn(int id, int i) {
  int n = panelBtnCount(id);
  int w = (L.W - 4) / n;
  Rect r = {(int16_t)(2 + i * w), (int16_t)(L.scoY + L.scoH - panelBtnH() - 3), (int16_t)(w - 2), (int16_t)panelBtnH()};
  return r;
}

Rect panelClose() {
  Rect r = {(int16_t)(L.W - 36), (int16_t)(L.scoY + 2), 34, 22};
  return r;
}

void drawPanel() {
  if (panelCtl < 0 || screen != SCR_MAIN) return;
  const Ctl& c = CTL[panelCtl];
  tft.fillRect(0, L.scoY, L.W, L.scoH, C_PANEL);
  tft.drawRect(0, L.scoY, L.W, L.scoH, C_ACCENT);

  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  int lw = tft.drawString(c.label, 8, L.scoY + 13, 2);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(ctlValue(panelCtl, true), 8 + lw + 10, L.scoY + 13, 2);

  Rect x = panelClose();
  tft.drawRoundRect(x.x, x.y, x.w, x.h, 4, C_EDGE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  tft.drawString("X", x.x + x.w / 2, x.y + x.h / 2, 2);

  Rect b = panelBar();
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 4, C_BG);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 4, C_EDGE);
  if (c.kind == K_OFFSET) {
    float t = constrain((c.offset - c.minV) / (c.maxV - c.minV), 0.0f, 1.0f);
    int cx = b.x + b.w / 2, vx = b.x + 2 + (int)(t * (b.w - 4));
    int a = min(cx, vx), w = abs(vx - cx);
    if (w) tft.fillRect(a, b.y + 3, w, b.h - 6, c.on ? C_AMBER : C_EDGE);
    tft.drawFastVLine(cx, b.y + 2, b.h - 4, C_DIM);
  } else {
    float mn, mx, step;
    levelRange(c, mn, mx, step);
    float t = constrain((c.value - mn) / (mx - mn), 0.0f, 1.0f);
    int w = (int)(t * (b.w - 4));
    if (w > 0) tft.fillRoundRect(b.x + 2, b.y + 2, w, b.h - 4, 3, C_ACCENT);
  }

  const char* labels[4] = {"-", "+", c.on ? "ON" : "OFF", "CLR"};
  for (int i = 0; i < panelBtnCount(panelCtl); i++) {
    Rect r = panelBtn(panelCtl, i);
    bool hot = (i == 2 && c.on);
    uint16_t fill = hot ? C_AMBER : C_KEY;
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, C_EDGE);
    tft.setTextColor(hot ? C_BG : C_TEXT, fill);
    tft.drawString(labels[i], r.x + r.w / 2, r.y + r.h / 2, i < 2 ? 4 : 2);
  }
}

void redrawMain() {
  if (dHeader) { drawHeader(); dHeader = false; }
  if (dSub)    { drawSub();    dSub = false; }
  if (dMeter)  { drawMeter();  dMeter = false; }
  if (panelCtl >= 0) {
    if (dPanel) { drawPanel(); dPanel = false; }
    dScope = scopeRepaint = false;
  } else if (dScope || scopeRepaint) {
    bool wm = wfMode();
    if (!wm) drawHistoryScope();
    else if (lastWfMode != wm || scopeReset) drawScope();
    else if (scopeRepaint && sprScope.getBuffer()) sprScope.pushSprite(0, L.scoY);
    dScope = scopeRepaint = scopeReset = false;
  }
  if (dCtl)    { drawCtlRow(); dCtl = false; }
  if (dTiles)  { drawNav();    dTiles = false; }
}

void showMain() {
  screen = SCR_MAIN;
  tft.fillScreen(C_BG);
  dHeader = dSub = dMeter = dScope = dTiles = dCtl = true;
  dPanel = panelCtl >= 0;
  lastWfMode = !wfMode();          // force a scope reset
  redrawMain();
  lastWfMode = wfMode();
}

// ============================================================================
// Network control
// ============================================================================
bool ntpStarted = false;

void startNetwork() {
  if (DEMO_MODE) return;
  rc.stop();
  rig.online = false;
  strncpy(tciHost, S.host.c_str(), sizeof tciHost - 1);
  tciHost[sizeof tciHost - 1] = 0;
  tciEnabled = true;              // TCI carries RIT / XIT / notch even without the waterfall
  updateIqWanted();
  tciRestart = true;
  strncpy(conHost, S.host.c_str(), sizeof conHost - 1);
  conHost[sizeof conHost - 1] = 0;
  conRestart = true;
  // Wi-Fi on first, then drop an old connection: on the Tab5 the radio is a separate ESP32-C6,
  // and calls made before its link is up fail ("ESP-Hosted link not yet up")
  WiFi.mode(WIFI_STA);
  if (WiFi.isConnected()) { WiFi.disconnect(); delay(50); }
  WiFi.setAutoReconnect(true);
  if (wifiConfigured()) WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  ntpStarted = false;
  if (webStarted) { web.stop(); webStarted = false; }
  udp.stop();
  udpStarted = false;
  rigLastTry = 0;
  updateLed();
}

void applyRotation() {
  halSetRotation(S.rot);
  computeLayout(S.rot);
  allocSprites();
  wfStatsInit = false;
  for (int i = 0; i < HAL_MAXW; i++) spec[i] = pkDb[i] = NAN;
}

// ============================================================================
// Setup screens: title bar, settings list, Wi-Fi list, keyboard
// ============================================================================
const int TITLE_H = 34;

bool inRect(int x, int y, const Rect& r) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

void drawTitleBar(const char* title, const char* left, const char* right) {
  tft.fillRect(0, 0, L.W, TITLE_H, C_PANEL);
  tft.drawFastHLine(0, TITLE_H - 1, L.W, C_EDGE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(title, L.W / 2, TITLE_H / 2, 2);
  if (left) {
    tft.drawRoundRect(3, 4, 64, TITLE_H - 8, 5, C_ACCENT);
    tft.setTextColor(C_ACCENT, C_PANEL);
    tft.drawString(left, 35, TITLE_H / 2, 2);
  }
  if (right) {
    tft.drawRoundRect(L.W - 67, 4, 64, TITLE_H - 8, 5, C_ACCENT);
    tft.setTextColor(C_ACCENT, C_PANEL);
    tft.drawString(right, L.W - 35, TITLE_H / 2, 2);
  }
}

// ----- settings list (several pages) -----
enum SetupRow { R_SSID, R_PASS, R_HOST, R_ROT, R_CAL, R_INV, R_SWAP, R_WF, R_SPAN, R_IQINV,
                R_PEAK, R_WFBLK, R_WFCON, R_BPLAN, R_UNITS, R_POTA, R_CLUSTER, R_SWRMAX, R_BGUARD, R_BRIGHT, R_DIM, R_NIGHT, R_SOLAR, R_KNOB, R_AUDIO, R_VOL, R_FW, R_RESET, R_COUNT };
// rows shown, in order (color inversion and red/blue swap only exist on SPI panels)
#if HAL_PANEL_OPTS
const uint8_t SETUP_ORDER[] = {R_SSID, R_PASS, R_HOST, R_ROT, R_CAL, R_INV, R_SWAP, R_WF, R_SPAN, R_IQINV,
                               R_PEAK, R_WFBLK, R_WFCON, R_BPLAN, R_UNITS, R_POTA, R_CLUSTER, R_SWRMAX, R_BGUARD, R_BRIGHT, R_DIM, R_NIGHT, R_SOLAR, R_KNOB, R_FW, R_RESET};
#else
const uint8_t SETUP_ORDER[] = {R_SSID, R_PASS, R_HOST, R_ROT, R_CAL, R_WF, R_SPAN, R_IQINV,
                               R_PEAK, R_WFBLK, R_WFCON, R_BPLAN, R_UNITS, R_POTA, R_CLUSTER, R_SWRMAX, R_BGUARD, R_BRIGHT, R_DIM, R_NIGHT, R_SOLAR, R_KNOB,
#if defined(HAL_AUDIO_TAB5)
                               R_AUDIO, R_VOL,
#endif
                               R_FW, R_RESET};
#endif
const int SETUP_N = sizeof(SETUP_ORDER);
const int SETUP_PER_PAGE = 6;
const int SETUP_PAGES = (SETUP_N + SETUP_PER_PAGE - 1) / SETUP_PER_PAGE;
int setupPage = 0;
bool netDirty = false;
uint32_t resetArmedAt = 0;

int setupRowH()  { return (L.H - TITLE_H) / SETUP_PER_PAGE; }
int setupFirst() { return setupPage * SETUP_PER_PAGE; }
int setupLast()  { return min(SETUP_N, setupFirst() + SETUP_PER_PAGE); }
int setupPos(int r) {
  for (int i = 0; i < SETUP_N; i++) if (SETUP_ORDER[i] == r) return i;
  return -1;
}

const char* setupLabel(int r) {
  static const char* LABELS[R_COUNT] = {"Wi-Fi network", "Password", "Radio IP", "Rotation", "Calibrate touch",
                                        "Invert colors", "Swap red/blue", "Waterfall", "Span", "Flip IQ",
                                        "Peak hold", "WF black level", "WF contrast", "Band plan", "Distance",
                                        "POTA spots", "Spot cluster", "SWR guard", "Band guard", "Brightness", "Dim after", "Night theme", "Solar data", "Tuning knob", "Radio audio", "Speaker volume", "Firmware",
                                        "Reset settings"};
  return LABELS[r];
}

String setupValue(int r) {
  switch (r) {
    case R_SSID:  return wifiConfigured() ? S.ssid : String("(not set)");
    case R_PASS:  return S.pass.length() ? String("********") : String("(none)");
    case R_HOST:  return S.host;
    case R_ROT:   return rotName(S.rot);
    case R_CAL:   return S.calValid ? "custom" : "default";
    case R_INV:   return S.invert ? "On" : "Off";
    case R_SWAP:  return S.swapRB ? "On" : "Off";
    case R_WF:    return S.wf ? "On" : "Off";
    case R_SPAN:  return String(SPANS[S.spanIdx] / 1000) + " kHz";
    case R_IQINV: return S.inv ? "On" : "Off";
    case R_PEAK:  return PEAK_S[S.peakIdx] ? String(PEAK_S[S.peakIdx]) + " s" : String("Off");
    case R_WFBLK: return (WF_BLACK[S.wfBlk] > 0 ? "+" : "") + String(WF_BLACK[S.wfBlk]) + " dB";
    case R_WFCON: return WF_CON_NAME[S.wfCon];
    case R_BPLAN:
      if (S.bandPlan == 0) return "Off";
      if (S.bandPlan == 1) return "Auto (Region " + String(regionFromGrid(myGrid)) + ")";
      return "Region " + String(S.bandPlan - 1);
    case R_UNITS: return S.miles ? "Miles" : "Kilometers";
    case R_POTA:  return S.pota ? "On" : "Off";
    case R_CLUSTER: return CLUSTER_NAME[S.cluster];
    case R_SWRMAX: {
      if (!S.swrMax) return "Off";
      char b[20];
      snprintf(b, sizeof b, "Stop above %.1f", SWR_LIMIT[S.swrMax]);
      return String(b);
    }
    case R_BGUARD: return S.bandGuard ? "On" : "Off";
    case R_BRIGHT: return String(BRIGHT_PCT[S.bright]) + "%";
    case R_DIM:    return S.dim ? String(DIM_MIN[S.dim]) + " min" : String("Never");
    case R_NIGHT:  return S.night ? "On" : "Off";
    case R_SOLAR:  return S.solar ? "On" : "Off";
    case R_KNOB:   return knobRowText();
    case R_AUDIO:  return S.audio ? String(webAudioStatus()) : String("Off");
    case R_VOL:    return String(S.vol * 10) + "%";
    case R_FW:     return otaRowText();
    case R_RESET: return (resetArmedAt && millis() - resetArmedAt < 4000) ? "Tap again" : "";
  }
  return "";
}

void drawSetupStatus() {
  String st;
  uint16_t col = C_DIM;
  if (DEMO_MODE) st = "demo mode";
  else if (WiFi.status() == WL_CONNECTED) { st = WiFi.localIP().toString(); col = C_GREEN; }
  else st = wifiConfigured() ? "connecting" : "no Wi-Fi";
  int x0 = 70, w = L.W - 140;
  tft.fillRect(x0, 2, w, TITLE_H - 4, C_PANEL);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  char t[16];
  snprintf(t, sizeof t, "SETUP %d/%d", setupPage + 1, SETUP_PAGES);
  tft.drawString(t, L.W / 2, 11, 2);
  tft.setTextColor(col, C_PANEL);
  tft.drawString(fitText(st, w, 1), L.W / 2, 26, 1);
}

void drawSetupRow(int r) {
  int pos = setupPos(r);
  if (pos < setupFirst() || pos >= setupLast()) return;
  int rh = setupRowH();
  int y = TITLE_H + (pos - setupFirst()) * rh;
  tft.fillRect(0, y, L.W, rh, C_BG);
  tft.drawFastHLine(0, y + rh - 1, L.W, C_GRID);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(r == R_RESET ? C_RED : C_DIM, C_BG);
  int lw = tft.drawString(setupLabel(r), 8, y + rh / 2, 2);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(r == R_RESET ? C_RED : C_TEXT, C_BG);
  tft.drawString(fitText(setupValue(r), L.W - lw - 34, 2), L.W - 20, y + rh / 2, 2);
  tft.setTextColor(C_EDGE, C_BG);
  tft.drawString(">", L.W - 6, y + rh / 2, 2);
}

void showSetup() {
  screen = SCR_SETUP;
  tft.fillScreen(C_BG);
  drawTitleBar("", "Done", setupPage == SETUP_PAGES - 1 ? "Back" : "More");
  drawSetupStatus();
  for (int p = setupFirst(); p < setupLast(); p++) drawSetupRow(SETUP_ORDER[p]);
  if (L.H - TITLE_H > SETUP_PER_PAGE * setupRowH()) {}   // leftover pixels stay background
}

// ----- Wi-Fi list -----
const int MAX_NETS = 12;
String netSsid[MAX_NETS];
int netRssi[MAX_NETS];
bool netOpen[MAX_NETS];
int netCount = 0;
String pendingSsid;

int wifiRowH() { return 32; }
int wifiRows() { return (L.H - TITLE_H) / wifiRowH(); }

void drawWifiList() {
  tft.fillRect(0, TITLE_H, L.W, L.H - TITLE_H, C_BG);
  int rh = wifiRowH();
  int shown = min(netCount, wifiRows() - 1);
  for (int i = 0; i <= shown; i++) {
    int y = TITLE_H + i * rh;
    tft.drawFastHLine(0, y + rh - 1, L.W, C_GRID);
    tft.setTextDatum(ML_DATUM);
    if (i == shown) {
      tft.setTextColor(C_ACCENT, C_BG);
      tft.drawString("Other network...", 8, y + rh / 2, 2);
      break;
    }
    bool current = netSsid[i] == S.ssid && WiFi.status() == WL_CONNECTED;
    tft.setTextColor(current ? C_GREEN : C_TEXT, C_BG);
    tft.drawString(fitText(netSsid[i], L.W - 70, 2), 8, y + rh / 2, 2);
    // signal bars
    int bars = netRssi[i] > -55 ? 4 : netRssi[i] > -65 ? 3 : netRssi[i] > -75 ? 2 : 1;
    int bx = L.W - 30;
    for (int k = 0; k < 4; k++) {
      int bh = 4 + k * 3;
      tft.fillRect(bx + k * 6, y + rh / 2 + 7 - bh, 4, bh, k < bars ? C_ACCENT : C_EDGE);
    }
    if (!netOpen[i]) {                               // small padlock
      int lx = L.W - 46, ly = y + rh / 2 - 2;
      tft.drawRoundRect(lx + 1, ly - 6, 6, 8, 3, C_DIM);
      tft.fillRect(lx, ly, 8, 7, C_DIM);
    }
  }
  if (netCount == 0) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString("No networks found - tap Scan", L.W / 2, L.H - 30, 2);
  }
}

void scanWifi() {
  tft.fillRect(0, TITLE_H, L.W, L.H - TITLE_H, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("Scanning...", L.W / 2, L.H / 2, 2);

  WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks();
  if (n < 0) { WiFi.disconnect(); delay(100); n = WiFi.scanNetworks(); }
  netCount = 0;
  for (int i = 0; i < n && netCount < MAX_NETS; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    int dup = -1;
    for (int k = 0; k < netCount; k++) if (netSsid[k] == s) dup = k;
    if (dup >= 0) { if (WiFi.RSSI(i) > netRssi[dup]) netRssi[dup] = WiFi.RSSI(i); continue; }
    netSsid[netCount] = s;
    netRssi[netCount] = WiFi.RSSI(i);
    netOpen[netCount] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
    netCount++;
  }
  WiFi.scanDelete();
  for (int a = 0; a < netCount; a++)                // strongest first
    for (int b = a + 1; b < netCount; b++)
      if (netRssi[b] > netRssi[a]) {
        String ts2 = netSsid[a]; netSsid[a] = netSsid[b]; netSsid[b] = ts2;
        int tr = netRssi[a]; netRssi[a] = netRssi[b]; netRssi[b] = tr;
        bool to = netOpen[a]; netOpen[a] = netOpen[b]; netOpen[b] = to;
      }
  if (WiFi.status() != WL_CONNECTED && wifiConfigured()) WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  drawWifiList();
}

void showWifi() {
  screen = SCR_WIFI;
  tft.fillScreen(C_BG);
  drawTitleBar("Wi-Fi", "Back", "Scan");
  scanWifi();
}

// ----- on-screen keyboard -----
const char* KB_ROWS[3][4] = {
  {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm._@"},
  {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._@"},
  {"!@#$%^&*()", "`~-_=+[]{}", "\\|;:'\",./?", "<>-_+#%&*@"},
};
const float KB_SPECIAL_U[6] = {1.5f, 1.5f, 3.0f, 1.5f, 1.0f, 1.5f};
const char* KB_SPECIAL[6] = {"Aa", "#+=", "space", "DEL", "ESC", "OK"};
const int KB_TOP = 42;

String kbText, kbTitle;
KeyTarget kbTarget = KT_PASS;
uint8_t kbLayer = 0;

int kbRowH() { return (L.H - KB_TOP) / 5; }
int kbKeyW() { return L.W / 10; }

void drawKbField() {
  tft.fillRect(0, 14, L.W, KB_TOP - 14, C_BG);
  tft.fillRoundRect(2, 15, L.W - 4, 25, 4, C_PANEL);
  tft.drawRoundRect(2, 15, L.W - 4, 25, 4, C_ACCENT);
  String shown = kbText;
  while (shown.length() && textW(tft, shown, 2) > L.W - 20) shown.remove(0, 1);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  int w = tft.drawString(shown, 8, 28, 2);
  tft.fillRect(9 + w, 20, 2, 16, C_ACCENT);         // cursor
}

void drawKbKey(int x, int y, int w, int h, const char* label, bool special) {
  tft.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 4, special ? C_PANEL : C_KEY);
  tft.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 4, C_EDGE);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(special ? C_ACCENT : C_TEXT, special ? C_PANEL : C_KEY);
  tft.drawString(label, x + w / 2, y + h / 2, (!special && h >= 40) ? 4 : 2);
}

void drawKeyboard() {
  tft.fillScreen(C_BG);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString(fitText(kbTitle, L.W - 8, 1), 4, 3, 1);
  drawKbField();
  int rh = kbRowH(), kw = kbKeyW();
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 10; c++) {
      char lab[2] = {KB_ROWS[kbLayer][r][c], 0};
      drawKbKey(c * kw, KB_TOP + r * rh, kw, rh, lab, false);
    }
  int x = 0, y = KB_TOP + 4 * rh;
  for (int k = 0; k < 6; k++) {
    int w = (int)(KB_SPECIAL_U[k] * kw);
    if (k == 5) w = L.W - x;
    const char* lab = KB_SPECIAL[k];
    if (k == 0) lab = kbLayer == 1 ? "abc" : "ABC";
    if (k == 1) lab = kbLayer == 2 ? "abc" : "#+=";
    drawKbKey(x, y, w, rh, lab, true);
    x += w;
  }
}

void showKeyboard(KeyTarget target, const String& title, const String& initial) {
  screen = SCR_KEYS;
  kbTarget = target;
  kbTitle = title;
  kbText = initial;
  kbLayer = 0;
  drawKeyboard();
}

void keyboardDone(bool ok) {
  if (!ok) {
    if (kbTarget == KT_DXCALL || kbTarget == KT_RST || kbTarget == KT_MTEXT || kbTarget == KT_FTMACRO) showMacros();
    else if (kbTarget == KT_MEMNAME) showMem();
    else showSetup();
    return;
  }
  kbText.trim();
  switch (kbTarget) {
    case KT_SSID:
      pendingSsid = kbText;
      showKeyboard(KT_PASS, "Password for " + pendingSsid + " (empty = open network)", "");
      return;
    case KT_PASS:
      if (pendingSsid.length()) { S.ssid = pendingSsid; pendingSsid = ""; }
      S.pass = kbText;
      saveSettings();
      startNetwork();
      netDirty = false;
      break;
    case KT_HOST:
      if (kbText.length()) S.host = kbText;
      saveSettings();
      startNetwork();
      netDirty = false;
      break;
    case KT_DXCALL:
      kbText.toUpperCase();
      dxCall = kbText;
      showMacros();
      return;
    case KT_RST:
      dxRst = kbText;
      showMacros();
      return;
    case KT_FTMACRO:
      S.ftm[ftEditIdx] = kbText;
      saveSettings();
      showMacros();
      return;
    case KT_MTEXT:
      if (kbText.length()) macroSendText(kbText.c_str());
      showMacros();
      return;
    case KT_MEMNAME:
      if (memEditIdx >= 0 && kbText.length()) {
        strncpy(mem[memEditIdx].name, kbText.c_str(), sizeof mem[0].name - 1);
        mem[memEditIdx].name[sizeof mem[0].name - 1] = 0;
        saveMems();
      }
      showMem();
      return;
  }
  showSetup();
}

// ----- band and mode picker sheets -----
Rect gridCell(int i, int cols, int rows) {
  int gw = L.W - 4, gh = L.H - TITLE_H - 4;
  int cw = gw / cols, ch = gh / rows;
  Rect r = {(int16_t)(2 + (i % cols) * cw + 2), (int16_t)(TITLE_H + 2 + (i / cols) * ch + 2), (int16_t)(cw - 4), (int16_t)(ch - 4)};
  return r;
}

void drawGridCell(const Rect& r, const char* big, const char* small, bool active, bool enabled) {
  uint16_t fill = active ? C_PASS : C_PANEL;
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, fill);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, active ? C_ACCENT : (enabled ? C_EDGE : C_GRID));
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(!enabled ? C_EDGE : (active ? C_ACCENT : C_TEXT), fill);
  bool sub2 = small && *small;
  int font = textW(tft, big, 4) <= r.w - 8 ? 4 : 2;
  tft.drawString(big, r.x + r.w / 2, r.y + r.h / 2 - (sub2 ? 6 : 0), font);
  if (sub2) {
    tft.setTextColor(C_DIM, fill);
    tft.drawString(small, r.x + r.w / 2, r.y + r.h / 2 + 14, 1);
  }
}

int sheetCols() { return screen == SCR_BAND ? 3 : (L.portrait ? 3 : 5); }
int sheetRows() { return screen == SCR_BAND ? 3 : (L.portrait ? 5 : 3); }

void showBandSheet() {
  screen = SCR_BAND;
  tft.fillScreen(C_BG);
  drawTitleBar("BAND", "Close", nullptr);
  int cur = bandIndex(rig.freq);
  for (int i = 0; i < NBANDS; i++) {
    char f[16];
    snprintf(f, sizeof f, "%.3f", bandMem[i] / 1e6);
    drawGridCell(gridCell(i, sheetCols(), sheetRows()), BANDS[i].name, f, i == cur, true);
  }
}

bool modeAvailable(int i) { return DEMO_MODE || consoleOk || i < FIRST_JE_MODE; }

void showModeSheet() {
  screen = SCR_MODE;
  tft.fillScreen(C_BG);
  drawTitleBar(consoleOk || DEMO_MODE ? "MODE" : "MODE (console off)", "Close", nullptr);
  for (int i = 0; i < NMODES; i++)
    drawGridCell(gridCell(i, sheetCols(), sheetRows()), MODES[i], "", !strcmp(MODES[i], curMode()), modeAvailable(i));
}

void onSheetPress(int x, int y) {
  if (y < TITLE_H) { if (x < 72) showMain(); return; }
  int n = screen == SCR_BAND ? NBANDS : NMODES;
  for (int i = 0; i < n; i++) {
    if (!inRect(x, y, gridCell(i, sheetCols(), sheetRows()))) continue;
    if (screen == SCR_BAND) setFreq(bandMem[i]);
    else if (modeAvailable(i)) setMode(MODES[i]);
    else return;
    showMain();
    return;
  }
}

// ----- direct frequency entry -----
const char* FE_KEYS[16] = {"7", "8", "9", "DEL",
                           "4", "5", "6", "CLR",
                           "1", "2", "3", "MHz",
                           ".", "0", "ESC", "kHz"};
String feText;
bool feError = false;

int feTop() { return L.portrait ? 64 : 48; }

Rect feKey(int i) {
  int kw = L.W / 4, kh = (L.H - feTop()) / 4;
  Rect r = {(int16_t)((i % 4) * kw), (int16_t)(feTop() + (i / 4) * kh), (int16_t)kw, (int16_t)kh};
  return r;
}

void drawFreqField() {
  int top = feTop();
  tft.fillRect(0, 0, L.W, top, C_BG);
  tft.setTextDatum(TL_DATUM);
  if (feError) { tft.setTextColor(C_RED, C_BG); tft.drawString("Out of range (0.1 - 60 MHz)", 4, 3, 1); }
  else { tft.setTextColor(C_DIM, C_BG); tft.drawString("Type a frequency, then MHz or kHz", 4, 3, 1); }
  tft.fillRoundRect(2, 13, L.W - 4, top - 16, 5, C_PANEL);
  tft.drawRoundRect(2, 13, L.W - 4, top - 16, 5, C_ACCENT);
  tft.setTextDatum(MR_DATUM);
  int cy = 13 + (top - 16) / 2;
  if (feText.length()) {
    tft.setTextColor(C_TEXT, C_PANEL);
    tft.drawString(feText, L.W - 12, cy, 4);
  } else {
    char b[24];
    snprintf(b, sizeof b, "%.3f kHz", rig.freq / 1000.0);
    tft.setTextColor(C_DIM, C_PANEL);
    tft.drawString(b, L.W - 12, cy, 4);
  }
}

void showFreqEntry() {
  screen = SCR_FREQ;
  feText = "";
  feError = false;
  tft.fillScreen(C_BG);
  drawFreqField();
  for (int i = 0; i < 16; i++) {
    Rect r = feKey(i);
    drawKbKey(r.x, r.y, r.w, r.h, FE_KEYS[i], (i % 4) == 3 || i == 14);
  }
}

void onFreqPress(int x, int y) {
  for (int i = 0; i < 16; i++) {
    if (!inRect(x, y, feKey(i))) continue;
    const char* k = FE_KEYS[i];
    feError = false;
    if (!strcmp(k, "DEL")) { if (feText.length()) feText.remove(feText.length() - 1); }
    else if (!strcmp(k, "CLR")) feText = "";
    else if (!strcmp(k, "ESC")) { showMain(); return; }
    else if (!strcmp(k, "MHz") || !strcmp(k, "kHz")) {
      double hz = atof(feText.c_str()) * (k[0] == 'M' ? 1e6 : 1e3);
      if (feText.length() && hz >= 100000 && hz <= 60000000) {
        setFreq((uint32_t)(hz + 0.5));
        showMain();
        return;
      }
      feError = true;
    } else if (feText.length() < 10) {
      if (!(k[0] == '.' && feText.indexOf(".") >= 0)) feText += k;
    }
    drawFreqField();
    return;
  }
}

// ----- touch calibration -----
// Four targets near the corners; a least-squares affine fit maps raw XPT2046
// readings to landscape coordinates, so swapped or mirrored axes are handled too.
int calStep = 0;                  // 0..3 = collecting, 4 = touch test
float calRx[4], calRy[4];
const int CAL_INSET = 24;

void calTarget(int i, int& x, int& y) {
  x = (i == 0 || i == 3) ? CAL_INSET : L.W - 1 - CAL_INSET;
  y = (i < 2) ? CAL_INSET : L.H - 1 - CAL_INSET;
}

void screenToLandscape(int x, int y, float& lx, float& ly) {
  switch (S.rot) {
    case 0:  lx = y;                ly = HAL_LH - 1 - x; break;
    case 2:  lx = HAL_LW - 1 - y;   ly = x;              break;
    case 3:  lx = HAL_LW - 1 - x;   ly = HAL_LH - 1 - y; break;
    default: lx = x;       ly = y;       break;
  }
}

bool solveAffine(const float* rx, const float* ry, const float* t, int n, float out[3]) {
  double sxx = 0, sxy = 0, sx = 0, syy = 0, sy = 0, sxt = 0, syt = 0, st = 0;
  for (int i = 0; i < n; i++) {
    sxx += (double)rx[i] * rx[i]; sxy += (double)rx[i] * ry[i]; sx += rx[i];
    syy += (double)ry[i] * ry[i]; sy += ry[i];
    sxt += (double)rx[i] * t[i];  syt += (double)ry[i] * t[i];  st += t[i];
  }
  double det = sxx * (syy * n - sy * sy) - sxy * (sxy * n - sy * sx) + sx * (sxy * sy - syy * sx);
  if (fabs(det) < 1e-6) return false;
  double da = sxt * (syy * n - sy * sy) - sxy * (syt * n - sy * st) + sx * (syt * sy - syy * st);
  double db = sxx * (syt * n - sy * st) - sxt * (sxy * n - sy * sx) + sx * (sxy * st - syt * sx);
  double dc = sxx * (syy * st - syt * sy) - sxy * (sxy * st - syt * sx) + sxt * (sxy * sy - syy * sx);
  out[0] = da / det; out[1] = db / det; out[2] = dc / det;
  return true;
}

void drawCalScreen() {
  tft.fillScreen(C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString("Touch calibration", L.W / 2, L.H / 2 - 26, 2);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("Press the center of each target", L.W / 2, L.H / 2 - 6, 1);
  tft.drawString("with a stylus until it moves", L.W / 2, L.H / 2 + 6, 1);
  char b[20];
  snprintf(b, sizeof b, "Point %d of 4", calStep + 1);
  tft.setTextColor(C_ACCENT, C_BG);
  tft.drawString(b, L.W / 2, L.H / 2 + 26, 2);
  int x, y;
  calTarget(calStep, x, y);
  tft.drawCircle(x, y, 10, C_ACCENT);
  tft.drawCircle(x, y, 3, C_ACCENT);
  tft.drawFastHLine(x - 16, y, 33, C_ACCENT);
  tft.drawFastVLine(x, y - 16, 33, C_ACCENT);
}

void startCalibration() {
  screen = SCR_CAL;
  calStep = 0;
  drawCalScreen();
}

void showTouchTest() {
  calStep = 4;
  tft.fillScreen(C_BG);
  drawTitleBar("Touch test", "Done", "Redo");
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("Draw on the screen: dots should", L.W / 2, L.H / 2 - 6, 1);
  tft.drawString("appear right under the stylus", L.W / 2, L.H / 2 + 6, 1);
  for (int i = 0; i < 4; i++) { int x, y; calTarget(i, x, y); tft.drawCircle(x, y, 6, C_EDGE); }
}

void finishCalibration() {
  float lx[4], ly[4], a[3], b[3];
  for (int i = 0; i < 4; i++) { int tx, ty; calTarget(i, tx, ty); screenToLandscape(tx, ty, lx[i], ly[i]); }
  bool ok = solveAffine(calRx, calRy, lx, 4, a) && solveAffine(calRx, calRy, ly, 4, b);
  float worst = 0;
  if (ok)
    for (int i = 0; i < 4; i++) {
      float ex = a[0] * calRx[i] + a[1] * calRy[i] + a[2] - lx[i];
      float ey = b[0] * calRx[i] + b[1] * calRy[i] + b[2] - ly[i];
      worst = max(worst, sqrtf(ex * ex + ey * ey));
    }
  if (!ok || worst > 20) {
    tft.fillScreen(C_BG);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_RED, C_BG);
    tft.drawString("Readings were inconsistent", L.W / 2, L.H / 2 - 8, 2);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString("Let's try again", L.W / 2, L.H / 2 + 12, 2);
    delay(1500);
    startCalibration();
    return;
  }
  for (int k = 0; k < 3; k++) { S.cal[k] = a[k]; S.cal[3 + k] = b[k]; }
  S.calValid = true;
  saveCal();
  Serial.printf("touch cal: %.5f %.5f %.2f | %.5f %.5f %.2f (fit error %.1f px)\n",
                S.cal[0], S.cal[1], S.cal[2], S.cal[3], S.cal[4], S.cal[5], worst);
  showTouchTest();
}

void onCalPress(int x, int y) {
  if (calStep >= 4) {                               // touch test
    if (y < TITLE_H) {
      if (x < 72) showSetup();
      else if (x > L.W - 72) startCalibration();
      return;
    }
    tft.fillCircle(x, y, 2, C_ACCENT);
    return;
  }
  // average raw readings for a moment while the stylus rests on the target
  long sx = 0, sy = 0;
  int n = 0;
  uint32_t t0 = millis();
  while (millis() - t0 < 350) {
    int rx, ry;
    if (halTouchRaw(rx, ry)) { sx += rx; sy += ry; n++; }
    delay(8);
  }
  if (n < 8) return;
  calRx[calStep] = (float)sx / n;
  calRy[calStep] = (float)sy / n;
  int tx, ty;
  calTarget(calStep, tx, ty);
  tft.fillCircle(tx, ty, 7, C_GREEN);
  delay(200);
  if (++calStep < 4) drawCalScreen();
  else finishCalibration();
}

// ----- FT8 / FT4 decodes from jeSDR (WSJT-X UDP protocol) -----
// jeSDR sends WSJT-X style UDP messages to the addresses set in its
// More > Logging programs. Messages are Qt QDataStream, big-endian:
//   magic 0xADBCCBDA, schema, type, id, then the payload.
//   type 1 Status: dial freq (u64), mode (utf8) ...
//   type 2 Decode: new (bool), time (ms since midnight), snr (i32), dt (double),
//                  df (u32), mode (utf8), message (utf8), low confidence (bool)
//   type 3 Clear
const int FT8_MAX = 40;
IPAddress wsjtFrom;              // jeSDR's address and port, learned from its packets
uint16_t wsjtFromPort = 0;
char wsjtId[32] = "jeSDR";
int decSel = -1;                 // selected decode (ring index), -1 = none
char decStatus[48] = "";
uint32_t decStatusAt = 0;
Ft8Decode ft8[FT8_MAX];
int ft8Head = 0;
bool ft8Dirty = false;
uint64_t wsjtDial = 0;
char wsjtMode[12] = "";

class QReader {
 public:
  QReader(const uint8_t* p, int n) : p_(p), n_(n), i_(0), ok(true) {}
  uint8_t u8() { if (i_ + 1 > n_) { ok = false; return 0; } return p_[i_++]; }
  uint32_t u32() {
    if (i_ + 4 > n_) { ok = false; return 0; }
    uint32_t v = ((uint32_t)p_[i_] << 24) | ((uint32_t)p_[i_ + 1] << 16) | ((uint32_t)p_[i_ + 2] << 8) | p_[i_ + 3];
    i_ += 4;
    return v;
  }
  uint64_t u64() { uint64_t hi = u32(); return (hi << 32) | u32(); }
  double f64() { uint64_t v = u64(); double d; memcpy(&d, &v, 8); return d; }
  void str(char* out, int max) {
    out[0] = 0;
    uint32_t len = u32();
    if (!ok || len == 0xFFFFFFFF) return;              // null string
    if (i_ + (int)len > n_) { ok = false; return; }
    int c = min((int)len, max - 1);
    memcpy(out, p_ + i_, c);
    out[c] = 0;
    i_ += len;
  }
 private:
  const uint8_t* p_;
  int n_, i_;
 public:
  bool ok;
};

const char* ft8ModeName(const char* m) {
  if (!strcmp(m, "~")) return "FT8";
  if (!strcmp(m, "+")) return "FT4";
  return m;
}

void ft8Clear() {
  ft8Count = 0;
  ft8Head = 0;
  ft8Unseen = false;
  ft8Dirty = dCtl = true;
}

void parseWsjtx(const uint8_t* b, int n) {
  QReader r(b, n);
  if (r.u32() != 0xADBCCBDA) return;
  r.u32();                                             // schema
  uint32_t type = r.u32();
  char id[32];
  r.str(id, sizeof id);
  if (r.ok && id[0]) { strncpy(wsjtId, id, sizeof wsjtId - 1); }
  if (!r.ok) return;
  if (type == 1) {                                     // status
    uint64_t dial = r.u64();
    char mode[12];
    r.str(mode, sizeof mode);
    if (!r.ok) return;
    if (dial != wsjtDial || strcmp(mode, wsjtMode)) {
      wsjtDial = dial;
      strncpy(wsjtMode, mode, sizeof wsjtMode - 1);
      ft8Dirty = true;
    }
  } else if (type == 2) {                              // decode
    r.u8();                                            // new
    uint32_t ms = r.u32();
    int32_t snr = (int32_t)r.u32();
    double dt = r.f64();
    uint32_t df = r.u32();
    Ft8Decode d;
    r.str(d.mode, sizeof d.mode);
    r.str(d.msg, sizeof d.msg);
    bool low = r.u8() != 0;
    if (!r.ok && !d.msg[0]) return;                    // older senders may omit trailing fields
    d.ms = ms;
    d.snr = (int16_t)constrain(snr, -99, 99);
    d.dt10 = (int16_t)constrain((int)lround(dt * 10), -99, 99);
    d.df = (uint16_t)min(df, (uint32_t)9999);
    d.lowConf = low;
    ft8Learn(d.msg);
    ft8[ft8Head] = d;
    ft8Head = (ft8Head + 1) % FT8_MAX;
    if (ft8Count < FT8_MAX) ft8Count++;
    if (decSel == ft8Head) decSel = -1;             // its slot was just reused
    ft8Unseen = screen != SCR_DECODES;
    ft8Dirty = dCtl = true;
  } else if (type == 3) {                              // clear
    ft8Clear();
  }
}

void pollUdp() {
  if (DEMO_MODE || WiFi.status() != WL_CONNECTED) { udpStarted = false; return; }
  if (!udpStarted) {
    IPAddress group;
    if (strlen(WSJTX_MULTICAST) && group.fromString(WSJTX_MULTICAST)) udp.beginMulticast(group, WSJTX_UDP_PORT);
    else udp.begin(WSJTX_UDP_PORT);
    udpStarted = true;
  }
  static uint8_t buf[1024];
  for (int k = 0; k < 8; k++) {
    int n = udp.parsePacket();
    if (n <= 0) break;
    if (n > (int)sizeof buf) { udp.flush(); continue; }
    n = udp.read(buf, sizeof buf);
    if (n > 0) { wsjtFrom = udp.remoteIP(); wsjtFromPort = udp.remotePort(); parseWsjtx(buf, n); }
  }
}

void demoDecodes() {                                   // a few sample lines for DEMO_MODE
  static uint32_t last = 0;
  static int k = 0;
  if (strncmp(curMode(), "FT", 2)) return;
  if (millis() - last < 2500) return;
  last = millis();
  const char* msgs[] = {"CQ K1ABC FN42", "W9XYZ K1ABC -12", "CQ DX JA1QRZ PM95", "K1ABC W9XYZ R-08",
                        "CQ POTA N0CALL EN34", "VK2DEF G4HIJ IO91", "W9XYZ K1ABC RR73", "CQ EA8ZZ IL18"};
  Ft8Decode d;
  time_t now = time(nullptr);
  d.ms = (uint32_t)((now % 86400) / 15 * 15) * 1000;
  d.snr = (int16_t)random(-22, 10);
  d.dt10 = (int16_t)random(-5, 12);
  d.df = (uint16_t)random(300, 2700);
  strcpy(d.mode, "~");
  strncpy(d.msg, msgs[k++ % 8], sizeof d.msg - 1);
  d.msg[sizeof d.msg - 1] = 0;
  d.lowConf = random(10) == 0;
  ft8Learn(d.msg);
  ft8[ft8Head] = d;
  ft8Head = (ft8Head + 1) % FT8_MAX;
  if (ft8Count < FT8_MAX) ft8Count++;
  ft8Unseen = screen != SCR_DECODES;
  ft8Dirty = dCtl = true;
}

void drawDecodesTitle() {
  int x0 = 70, w = L.W - 140;
  tft.fillRect(x0, 2, w, TITLE_H - 4, C_PANEL);
  const char* m = wsjtMode[0] ? wsjtMode : (ft8Count ? ft8ModeName(ft8[(ft8Head + FT8_MAX - 1) % FT8_MAX].mode) : "FT8");
  char t[32];
  if (wsjtDial) snprintf(t, sizeof t, "%s %.3f", m, wsjtDial / 1e6);
  else snprintf(t, sizeof t, "%s decodes", m);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(t, L.W / 2, 11, 2);
  String st = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() + ":" + WSJTX_UDP_PORT : String("no Wi-Fi");
  if (DEMO_MODE) st = "demo data";
  bool showStatus = decStatus[0] && millis() - decStatusAt < 5000;
  if (showStatus) st = decStatus;
  tft.setTextColor(showStatus ? C_AMBER : C_DIM, C_PANEL);
  tft.drawString(fitText(st, w, 1), L.W / 2, 26, 1);
}

const int DEC_FOOT_H = 30;
const char* DEC_MODES[3] = {"FT8", "FT4", "FT2"};

Rect decModeBtn(int i) {
  int w = (L.W - 8) / 3;
  Rect r = {(int16_t)(2 + i * (w + 2)), (int16_t)(L.H - DEC_FOOT_H + 2), (int16_t)w, (int16_t)(DEC_FOOT_H - 4)};
  return r;
}

void drawDecodeFooter() {
  tft.fillRect(0, L.H - DEC_FOOT_H, L.W, DEC_FOOT_H, C_BG);
  tft.drawFastHLine(0, L.H - DEC_FOOT_H, L.W, C_EDGE);
  bool avail = DEMO_MODE || consoleOk;
  for (int i = 0; i < 3; i++) {
    Rect r = decModeBtn(i);
    const char* lbl;
    uint16_t fill = C_PANEL, edge = C_EDGE, txt = C_TEXT;
    if (decSel >= 0) {                              // a decode is selected
      const char* SEL[3] = {"ANSWER", "HALT", "CANCEL"};
      lbl = SEL[i];
      if (i == 0) { fill = C_GREEN; txt = C_BG; edge = C_GREEN; }
      if (i == 1) { fill = C_TXBG; txt = C_RED; edge = C_RED; }
    } else {
      lbl = DEC_MODES[i];
      bool on = !strcmp(curMode(), DEC_MODES[i]);
      if (on) { fill = C_PASS; edge = C_ACCENT; txt = C_ACCENT; }
      if (!avail) txt = C_EDGE;
    }
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, fill);
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, edge);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(txt, fill);
    tft.drawString(lbl, r.x + r.w / 2, r.y + r.h / 2, 2);
  }
}

void setDecStatus(const char* t) {
  strncpy(decStatus, t, sizeof decStatus - 1);
  decStatus[sizeof decStatus - 1] = 0;
  decStatusAt = millis();
}

// WSJT-X "Reply" (type 4): the same message GridTracker sends when you click a decode
void sendWsjtReply(const Ft8Decode& d) {
  uint8_t b[200];
  int o = 0;
  auto u32 = [&](uint32_t v) { b[o++] = v >> 24; b[o++] = v >> 16; b[o++] = v >> 8; b[o++] = v; };
  auto str = [&](const char* t) { uint32_t n = strlen(t); u32(n); memcpy(b + o, t, n); o += n; };
  u32(0xADBCCBDA); u32(2); u32(4);
  str(wsjtId);
  u32(d.ms);
  u32((uint32_t)(int32_t)d.snr);
  double dt = d.dt10 / 10.0;
  uint64_t dv; memcpy(&dv, &dt, 8);
  u32((uint32_t)(dv >> 32)); u32((uint32_t)dv);
  u32(d.df);
  str(d.mode);
  str(d.msg);
  b[o++] = d.lowConf ? 1 : 0;
  b[o++] = 0;                                       // keyboard modifiers
  udp.beginPacket(wsjtFrom, wsjtFromPort);
  udp.write(b, o);
  udp.endPacket();
}

void drawDecodes() {
  const int rh = 12, top = TITLE_H + 3;
  int rows = (L.H - DEC_FOOT_H - top) / rh;
  drawDecodeFooter();
  tft.fillRect(0, TITLE_H, L.W, L.H - TITLE_H - DEC_FOOT_H, C_BG);
  drawDecodesTitle();
  if (!ft8Count) {
    int cy = TITLE_H + (L.H - TITLE_H - DEC_FOOT_H) / 2;
    const char* m = curMode();
    bool ftMode = !strcmp(m, "FT8") || !strcmp(m, "FT4") || !strcmp(m, "FT2");
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(ftMode ? C_TEXT : C_AMBER, C_BG);
    char t[48];
    if (ftMode) snprintf(t, sizeof t, "Decoding %s...", m);
    else snprintf(t, sizeof t, "The radio is in %s", m);
    tft.drawString(t, L.W / 2, cy - 22, 2);
    tft.setTextColor(C_DIM, C_BG);
    if (ftMode) tft.drawString("decodes appear after each period", L.W / 2, cy - 4, 1);
    else if (DEMO_MODE || consoleOk) tft.drawString("tap FT8, FT4 or FT2 below to start", L.W / 2, cy - 4, 1);
    else tft.drawString("jeSDR console (port 8081) not reachable", L.W / 2, cy - 4, 1);
    String me = (WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : String("<this display>")) + ":" + WSJTX_UDP_PORT;
    if (feedRegistered) tft.drawString("decode feed registered in jeSDR", L.W / 2, cy + 12, 1);
    else {
      tft.drawString("jeSDR > More > Logging programs >", L.W / 2, cy + 12, 1);
      tft.drawString("WSJT-X UDP: add " + me, L.W / 2, cy + 24, 1);
    }
    return;
  }
  int maxc = (L.W - 6) / 6;
  char line[96];
  uint32_t prevSlot = 0xFFFFFFFF;
  tft.setTextDatum(TL_DATUM);
  for (int r = 0; r < rows && r < ft8Count; r++) {           // newest first
    int idx = (ft8Head - 1 - r + 2 * FT8_MAX) % FT8_MAX;
    const Ft8Decode& d = ft8[idx];
    int y = top + r * rh;
    unsigned long sec = d.ms / 1000;
    uint32_t slot = d.ms / (strcmp(d.mode, "+") ? 15000 : 7500);
    if (r && slot != prevSlot) tft.drawFastHLine(0, y - 1, L.W, C_GRID);   // new period
    prevSlot = slot;
    if (L.portrait)
      snprintf(line, sizeof line, "%02lu%02lu%02lu %3d %4u %s", sec / 3600, (sec / 60) % 60, sec % 60, d.snr, d.df, d.msg);
    else if (L.W < 400)                              // mode is in the title; keep room for distance
      snprintf(line, sizeof line, "%02lu%02lu%02lu %3d %4.1f %4u %s", sec / 3600, (sec / 60) % 60, sec % 60,
               d.snr, d.dt10 / 10.0, d.df, d.msg);
    else
      snprintf(line, sizeof line, "%02lu%02lu%02lu %3d %4.1f %4u %-3s %s", sec / 3600, (sec / 60) % 60, sec % 60,
               d.snr, d.dt10 / 10.0, d.df, ft8ModeName(d.mode), d.msg);
    // distance and bearing to the sender, right-aligned when there is room
    char db[20] = "";
    bool deg = false;
    int dist, brg;
    if (ft8DistBearing(d.msg, dist, brg)) {
      const char* u = S.miles ? "mi" : "km";
      snprintf(db, sizeof db, "%d%s %3d ", dist, u, brg);     // trailing space: room for the degree ring
      deg = true;
      if ((int)(strlen(line) + strlen(db)) + 1 > maxc) { snprintf(db, sizeof db, "%d%s", dist, u); deg = false; }
      if ((int)(strlen(line) + strlen(db)) + 1 > maxc) db[0] = 0;
    }
    if ((int)strlen(line) > maxc) line[maxc] = 0;
    bool cq = !strncmp(d.msg, "CQ ", 3) || !strcmp(d.msg, "CQ");
    uint16_t bg = idx == decSel ? C_PASS : C_BG;
    if (idx == decSel) tft.fillRect(0, y, L.W, rh, C_PASS);
    tft.setTextColor(d.lowConf ? C_DIM : (cq ? C_GREEN : C_TEXT), bg);
    tft.drawString(line, 3, y + 2, 1);
    if (db[0]) {
      tft.setTextDatum(TR_DATUM);
      tft.setTextColor(C_ACCENT, bg);
      tft.drawString(db, L.W - 3, y + 2, 1);
      if (deg) tft.drawCircle(L.W - 6, y + 3, 1, C_ACCENT);
      tft.setTextDatum(TL_DATUM);
    }
  }
}

void showDecodes() {
  screen = SCR_DECODES;
  decSel = -1;
  panelCtl = -1;
  ft8Unseen = false;
  tft.fillScreen(C_BG);
  drawTitleBar("", "Close", "Clear");
  drawDecodes();
  ft8Dirty = false;
}

void onDecodesPress(int x, int y) {
  if (y >= L.H - DEC_FOOT_H) {
    for (int i = 0; i < 3; i++) {
      if (!inRect(x, y, decModeBtn(i))) continue;
      if (decSel >= 0) {
        const Ft8Decode& d = ft8[decSel];
        if (i == 0) {                               // ANSWER: jeSDR calls this station
          if (DEMO_MODE) setDecStatus("demo: would answer");
          else if (!wsjtFromPort) setDecStatus("no packets from jeSDR yet");
          else {
            char t[48];
            if (!txAllowed(t, sizeof t)) setDecStatus(t);
            else { sendWsjtReply(d); snprintf(t, sizeof t, "answering: %.36s", d.msg); setDecStatus(t); }
          }
        } else if (i == 1) {                        // HALT
          consoleQueue("ft8 halt");
          setDecStatus("halt sent");
        }
        decSel = -1;
      } else if (DEMO_MODE || consoleOk) {
        setMode(DEC_MODES[i]);
      }
      drawDecodes();
    }
    return;
  }
  if (y >= TITLE_H + 3) {                           // tap a decode to select it
    int r = (y - TITLE_H - 3) / 12;
    if (r < ft8Count) {
      int idx = (ft8Head - 1 - r + 2 * FT8_MAX) % FT8_MAX;
      decSel = (decSel == idx) ? -1 : idx;
      drawDecodes();
    }
    return;
  }
  if (y >= TITLE_H) return;
  if (x < 72) showMain();
  else if (x > L.W - 72) { ft8Clear(); drawDecodes(); ft8Dirty = false; }
}

// ============================================================================
// Macros screen (full screen)
//
// CW ............ jeSDR's CW macros CWM1-8, sent with "cwtext <text>"
// RTTY/PSK/JTTY . jeSDR's RTTY/PSK macros RTM1-8, sent with "<mode> send <text>"
// FT8/FT4/FT2 ... CQ, HALT, HUNT, DECODES, plus four editable free-text macros
//                 M1-M4 ("ft8 cq|halt|hunt", "ft8 text <text>")
// voice ......... voice keyer messages 1-8 ("vk play N")
// {MYCALL} and {MYGRID} come from jeSDR; {CALL} and {RST} from the fields on top.
// The display fills the variables in itself and refuses to send a macro with an
// empty or unknown one. STOP sends the mode's stop command and "rx".
// ============================================================================
enum MacroSetId { MS_NONE, MS_CW, MS_TEXT, MS_FT, MS_VOICE, MS_JS8 };
char macroStatus[64] = "";
bool ftHunt = false;
bool lastMacroPtt = false;

int macroSet() {
  const char* m = curMode();
  if (!strncmp(m, "CW", 2)) return MS_CW;
  if (!strcmp(m, "RTTY") || !strcmp(m, "PSK") || !strcmp(m, "JTTY")) return MS_TEXT;
  if (!strncmp(m, "FT", 2)) return MS_FT;
  if (!strcmp(m, "USB") || !strcmp(m, "LSB") || !strcmp(m, "AM") || !strcmp(m, "FM")) return MS_VOICE;
  if (!strcmp(m, "JS8")) return MS_JS8;
  return MS_NONE;
}

String macroSetName(bool longForm) {
  switch (macroSet()) {
    case MS_CW:    return longForm ? "CW MACROS" : "CW";
    case MS_TEXT:  return longForm ? String(curMode()) + " MACROS" : String(curMode());
    case MS_FT:    return longForm ? String(curMode()) + " CONTROL" : String(curMode());
    case MS_VOICE: return longForm ? "VOICE KEYER" : "VK";
    case MS_JS8:   return longForm ? "JS8" : "JS8";
  }
  return longForm ? "MACROS" : "--";
}

bool macroHasDx() { int m = macroSet(); return m == MS_CW || m == MS_TEXT; }
bool macroCanType() { int m = macroSet(); return m == MS_CW || m == MS_TEXT || m == MS_JS8; }

void setMacroStatus(const char* t) {
  strncpy(macroStatus, t, sizeof macroStatus - 1);
  macroStatus[sizeof macroStatus - 1] = 0;
}

void macroSplit(const char* raw, char* label, int ll, const char** text) {
  const char* bar = strchr(raw, '|');
  if (bar) {
    int n = min((int)(bar - raw), ll - 1);
    memcpy(label, raw, n);
    label[n] = 0;
    *text = bar + 1;
  } else {
    strncpy(label, raw, ll - 1);
    label[ll - 1] = 0;
    *text = raw;
  }
}

// fills in {MYCALL} {MYGRID} {CALL} {RST}; false + reason if one is empty or unknown
bool expandMacro(const char* in, char* out, int cap, char* why, int wcap) {
  int o = 0;
  why[0] = 0;
  while (*in && o < cap - 1) {
    if (*in == '{') {
      const char* e = strchr(in, '}');
      if (e) {
        char var[16];
        int n = min((int)(e - in - 1), 15);
        memcpy(var, in + 1, n);
        var[n] = 0;
        const char* val = nullptr;
        if (!strcasecmp(var, "MYCALL")) val = myCall;
        else if (!strcasecmp(var, "MYGRID")) val = myGrid;
        else if (!strcasecmp(var, "CALL")) val = dxCall.c_str();
        else if (!strcasecmp(var, "RST")) val = dxRst.c_str();
        if (!val) { snprintf(why, wcap, "{%s} is unknown", var); return false; }
        if (!*val) { snprintf(why, wcap, "{%s} is empty", var); return false; }
        while (*val && o < cap - 1) out[o++] = *val++;
        in = e + 1;
        continue;
      }
    }
    out[o++] = *in++;
  }
  out[o] = 0;
  return true;
}

void modeLower(char* out, int cap) {
  int k = 0;
  for (const char* p = curMode(); *p && k < cap - 1; p++) out[k++] = tolower(*p);
  out[k] = 0;
}

// send text in the current mode (macro or typed)
void macroSendText(const char* text) {
  if (!DEMO_MODE && !consoleOk) { setMacroStatus("jeSDR console not reachable"); return; }
  char why[48];
  if (!txAllowed(why, sizeof why)) { setMacroStatus(why); return; }
  char cmd[160], m[8];
  int ms = macroSet();
  if (ms == MS_CW) {
    char up[130];
    int k = 0;
    for (const char* p = text; *p && k < 129; p++) up[k++] = toupper(*p);
    up[k] = 0;
    snprintf(cmd, sizeof cmd, "cwtext %s", up);
  } else if (ms == MS_TEXT || ms == MS_JS8) {
    modeLower(m, sizeof m);
    snprintf(cmd, sizeof cmd, "%s send %s", m, text);
  } else {
    return;
  }
  if (DEMO_MODE) { char t[64]; snprintf(t, sizeof t, "demo: %.54s", text); setMacroStatus(t); return; }
  consoleQueue(cmd);
  char t[64];
  snprintf(t, sizeof t, "sent: %.56s", text);
  setMacroStatus(t);
}

void macroCommand(const char* cmd, const char* status) {
  if (!DEMO_MODE && !consoleOk) { setMacroStatus("jeSDR console not reachable"); return; }
  if (!DEMO_MODE) consoleQueue(cmd);
  setMacroStatus(status);
}

void macroStop() {
  char cmd[24], m[8];
  switch (macroSet()) {
    case MS_CW:    strcpy(cmd, "cwstop"); break;
    case MS_FT:    strcpy(cmd, "ft8 halt"); break;
    case MS_VOICE: strcpy(cmd, "vk stop"); break;
    case MS_JS8:   strcpy(cmd, "js8 halt"); break;
    case MS_TEXT:  modeLower(m, sizeof m); snprintf(cmd, sizeof cmd, "%s stop", m); break;
    default:       cmd[0] = 0; break;
  }
  if (!DEMO_MODE) {
    if (cmd[0]) consoleQueue(cmd);
    consoleQueue("rx");                             // un-key, whatever keyed it
  }
  setMacroStatus("STOP sent");
}

// ----- layout -----
const int MAC_DX_H = 28;
const int MAC_BOT_H = 34;
int macroCols() { return L.portrait ? 2 : 4; }
int macroRows() { return L.portrait ? 4 : 2; }
int macroTop() { return TITLE_H + (macroHasDx() ? MAC_DX_H + 6 : 4); }

Rect macroCell(int i) {
  int top = macroTop(), bot = L.H - MAC_BOT_H - 4;
  int cols = macroCols(), rows = macroRows();
  int cw = (L.W - 4) / cols, ch = (bot - top) / rows;
  Rect r = {(int16_t)(2 + (i % cols) * cw + 1), (int16_t)(top + (i / cols) * ch + 1), (int16_t)(cw - 2), (int16_t)(ch - 2)};
  return r;
}

Rect dxCallRect() { Rect r = {2, (int16_t)(TITLE_H + 3), (int16_t)((L.W - 8) * 62 / 100), MAC_DX_H}; return r; }
Rect dxRstRect() {
  Rect c = dxCallRect();
  Rect r = {(int16_t)(c.x + c.w + 4), c.y, (int16_t)(L.W - c.w - 8), MAC_DX_H};
  return r;
}
Rect macroTypeBtn() {
  int w = L.portrait ? 64 : 76;
  Rect r = {2, (int16_t)(L.H - MAC_BOT_H), (int16_t)w, (int16_t)(MAC_BOT_H - 2)};
  return r;
}

Rect macroMapBtn() {
  int w = L.portrait ? 52 : 64;
  Rect r = {(int16_t)(L.W - w - 2), (int16_t)(L.H - MAC_BOT_H), (int16_t)w, (int16_t)(MAC_BOT_H - 2)};
  return r;
}

// label + preview for cell i of the current set; false = empty cell
bool macroCellInfo(int i, char* label, int ll, char* preview, int pl, bool& hot) {
  hot = false;
  preview[0] = 0;
  switch (macroSet()) {
    case MS_CW: case MS_TEXT: {
      const char* raw = macroSet() == MS_CW ? cwMacro[i] : rtMacro[i];
      const char* text;
      macroSplit(raw, label, ll, &text);
      strncpy(preview, text, pl - 1);
      preview[pl - 1] = 0;
      return raw[0] != 0;
    }
    case MS_FT: {
      if (i >= 4) {                                 // editable FT macros
        const String& m = S.ftm[i - 4];
        if (!m.length()) {
          snprintf(label, ll, "M%d", i - 3);
          strncpy(preview, ftEdit ? "tap to edit" : "empty", pl - 1); preview[pl - 1] = 0;
          return true;
        }
        const char* text;
        macroSplit(m.c_str(), label, ll, &text);
        strncpy(preview, ftEdit ? "tap to edit" : text, pl - 1); preview[pl - 1] = 0;
        hot = ftEdit;
        return true;
      }
      const char* L8[4] = {"CQ", "HALT", "HUNT", "DECODES"};
      const char* P8[4] = {"call CQ next slot", "stop transmitting", "", "decode list"};
      strncpy(label, L8[i], ll - 1); label[ll - 1] = 0;
      strncpy(preview, i == 2 ? (ftHunt ? "on" : "off") : P8[i], pl - 1); preview[pl - 1] = 0;
      hot = (i == 1) || (i == 2 && ftHunt);
      return true;
    }
    case MS_VOICE: {
      const char* VK[8] = {"CQ", "QRZ", "73", "MSG 4", "MSG 5", "MSG 6", "MSG 7", "MSG 8"};
      strncpy(label, VK[i], ll - 1); label[ll - 1] = 0;
      snprintf(preview, pl, "voice keyer %d", i + 1);
      return true;
    }
  }
  return false;
}

void drawMacroTitle() {
  tft.fillRect(0, 0, L.W, TITLE_H, C_PANEL);
  tft.drawFastHLine(0, TITLE_H - 1, L.W, C_EDGE);
  tft.drawRoundRect(3, 4, 64, TITLE_H - 8, 5, C_ACCENT);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_ACCENT, C_PANEL);
  tft.drawString("Close", 35, TITLE_H / 2, 2);
  tft.fillRoundRect(L.W - 67, 4, 64, TITLE_H - 8, 5, C_RED);   // STOP, always available
  tft.setTextColor(C_TEXT, C_RED);
  tft.drawString("STOP", L.W - 35, TITLE_H / 2, 2);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(macroSetName(true), L.W / 2, 11, 2);
  char line[40];
  if (rig.ptt) {
    tft.setTextColor(C_RED, C_PANEL);
    tft.drawString("TRANSMITTING", L.W / 2, 26, 1);
  } else {
    if (macroSet() == MS_CW && CTL[C_WPM].known) snprintf(line, sizeof line, "%d wpm  %s", (int)CTL[C_WPM].value, myCall);
    else snprintf(line, sizeof line, "%s", myCall[0] ? myCall : "MYCALL not set in jeSDR");
    tft.setTextColor(myCall[0] ? C_DIM : C_AMBER, C_PANEL);
    tft.drawString(line, L.W / 2, 26, 1);
  }
}

void drawMacroBottom() {
  int y = L.H - MAC_BOT_H;
  tft.fillRect(0, y - 2, L.W, MAC_BOT_H + 2, C_BG);
  Rect r = macroTypeBtn();
  bool ft = macroSet() == MS_FT;
  bool en = ft || macroCanType();
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, C_PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, en ? C_ACCENT : C_GRID);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(en ? C_ACCENT : C_EDGE, C_PANEL);
  if (ft && ftEdit) {
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, C_ACCENT);
    tft.setTextColor(C_BG, C_ACCENT);
  }
  tft.drawString(ft ? (ftEdit ? "DONE" : "EDIT") : "TYPE", r.x + r.w / 2, r.y + r.h / 2, 2);
  Rect mb = macroMapBtn();                         // who heard me
  tft.fillRoundRect(mb.x, mb.y, mb.w, mb.h, 5, C_PANEL);
  tft.drawRoundRect(mb.x, mb.y, mb.w, mb.h, 5, C_ACCENT);
  tft.setTextColor(C_ACCENT, C_PANEL);
  tft.drawString("MAP", mb.x + mb.w / 2, mb.y + mb.h / 2, 2);
  tft.setTextDatum(MC_DATUM);
  int sx = r.x + r.w + 6, sw = mb.x - sx - 4;
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(macroStatus[0] ? C_TEXT : C_DIM, C_BG);
  String st = macroStatus[0] ? String(macroStatus) : String(macroCanType() ? "tap a macro or TYPE" : "");
  if (ft && ftEdit) st = "edit mode: tap M1-M4 to change them";
  tft.drawString(fitText(st, sw, 1), sx, y + MAC_BOT_H / 2 - 1, 1);
}

void drawMacroDx() {
  if (!macroHasDx()) return;
  Rect c = dxCallRect(), r = dxRstRect();
  tft.fillRect(0, TITLE_H, L.W, MAC_DX_H + 6, C_BG);
  const Rect* rs[2] = {&c, &r};
  const char* cap[2] = {"CALL", "RST"};
  String val[2] = {dxCall, dxRst};
  for (int i = 0; i < 2; i++) {
    const Rect& q = *rs[i];
    tft.fillRoundRect(q.x, q.y, q.w, q.h, 5, C_PANEL);
    tft.drawRoundRect(q.x, q.y, q.w, q.h, 5, C_EDGE);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(C_DIM, C_PANEL);
    int cw = tft.drawString(cap[i], q.x + 6, q.y + q.h / 2, 1);
    tft.setTextColor(val[i].length() ? C_TEXT : C_EDGE, C_PANEL);
    tft.drawString(val[i].length() ? val[i] : String("tap to enter"), q.x + 12 + cw, q.y + q.h / 2, 2);
  }
}

void drawMacros() {
  tft.fillScreen(C_BG);
  drawMacroTitle();
  drawMacroDx();
  int ms = macroSet();
  if (ms == MS_NONE || ms == MS_JS8) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_DIM, C_BG);
    int cy = (TITLE_H + L.H - MAC_BOT_H) / 2;
    if (ms == MS_JS8) tft.drawString("JS8: use TYPE to send a message", L.W / 2, cy, 2);
    else {
      char t[48];
      snprintf(t, sizeof t, "No macros in %s", curMode());
      tft.drawString(t, L.W / 2, cy - 10, 2);
      tft.drawString("switch to CW, RTTY, PSK, FT8 or a voice mode", L.W / 2, cy + 10, 1);
    }
  } else {
    for (int i = 0; i < 8; i++) {
      Rect r = macroCell(i);
      char label[24], preview[100];
      bool hot;
      if (!macroCellInfo(i, label, sizeof label, preview, sizeof preview, hot)) {
        tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, C_GRID);
        continue;
      }
      bool stop = ms == MS_FT && i == 1;
      uint16_t fill = stop ? C_TXBG : (hot ? C_PASS : C_PANEL);
      uint16_t edge = stop ? C_RED : (hot ? C_GREEN : C_EDGE);
      tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, fill);
      tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, edge);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(stop ? C_RED : C_TEXT, fill);
      int font = textW(tft, label, 4) <= r.w - 8 ? 4 : 2;
      tft.drawString(label, r.x + r.w / 2, r.y + r.h / 2 - 7, font);
      tft.setTextColor(C_DIM, fill);
      tft.drawString(fitText(preview, r.w - 6, 1), r.x + r.w / 2, r.y + r.h / 2 + 14, 1);
    }
  }
  drawMacroBottom();
  macroDirty = false;
}

void showMacros() {
  screen = SCR_MACROS;
  panelCtl = -1;
  if (!DEMO_MODE) macroFetch = true;                // refresh from jeSDR every time
  lastMacroPtt = rig.ptt;
  drawMacros();
}

void onMacroCell(int i) {
  char label[24], preview[100];
  bool hot;
  if (!macroCellInfo(i, label, sizeof label, preview, sizeof preview, hot)) return;
  char status[64];
  // FT CQ / hunt on / free text and the voice keyer transmit; HALT, hunt off and DECODES don't
  bool txCell = (macroSet() == MS_FT && (i == 0 || (i == 2 && !ftHunt) || (i >= 4 && !ftEdit))) || macroSet() == MS_VOICE;
  if (txCell && !txAllowed(status, sizeof status)) { setMacroStatus(status); drawMacros(); return; }
  switch (macroSet()) {
    case MS_CW: case MS_TEXT: {
      const char* raw = macroSet() == MS_CW ? cwMacro[i] : rtMacro[i];
      const char* text;
      char lab[24], out[130], why[40];
      macroSplit(raw, lab, sizeof lab, &text);
      if (!expandMacro(text, out, sizeof out, why, sizeof why)) {
        snprintf(status, sizeof status, "%s: not sent, %s", lab, why);
        setMacroStatus(status);
        break;
      }
      macroSendText(out);
      break;
    }
    case MS_FT:
      if (i == 0) macroCommand("ft8 cq", "CQ: calling in the next slot");
      else if (i == 1) macroCommand("ft8 halt", "HALT sent");
      else if (i == 2) { ftHunt = !ftHunt; macroCommand(ftHunt ? "ft8 hunt on" : "ft8 hunt off", ftHunt ? "hunt on" : "hunt off"); }
      else if (i == 3) { showDecodes(); return; }
      else if (ftEdit) {                            // edit mode: open the macro on the keyboard
        ftEditIdx = i - 4;
        char t[48];
        snprintf(t, sizeof t, "FT macro %d   LABEL|text   e.g. TNX|TNX 73 GL", i - 3);
        showKeyboard(KT_FTMACRO, t, S.ftm[ftEditIdx]);
        return;
      } else {                                      // send the macro as FT free text
        const String& m = S.ftm[i - 4];
        if (!m.length()) { setMacroStatus("empty macro: tap EDIT to set it"); break; }
        const char* text;
        char lab[24], out[64], why[40], cmd[96];
        macroSplit(m.c_str(), lab, sizeof lab, &text);
        if (!expandMacro(text, out, sizeof out, why, sizeof why)) {
          snprintf(status, sizeof status, "%s: not sent, %s", lab, why);
          setMacroStatus(status);
          break;
        }
        for (char* q = out; *q; q++) *q = toupper(*q);
        snprintf(cmd, sizeof cmd, "ft8 text %s", out);
        snprintf(status, sizeof status, "free text: %.48s", out);
        macroCommand(cmd, status);
      }
      break;
    case MS_VOICE: {
      char cmd[16];
      snprintf(cmd, sizeof cmd, "vk play %d", i + 1);
      snprintf(status, sizeof status, "voice keyer %d (%s)", i + 1, label);
      macroCommand(cmd, status);
      break;
    }
  }
  drawMacros();
}

void onMacrosPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) { ftEdit = false; showMain(); }
    else if (x > L.W - 72) { macroStop(); drawMacroBottom(); }
    return;
  }
  if (macroHasDx()) {
    if (inRect(x, y, dxCallRect())) { showKeyboard(KT_DXCALL, "Call sign of the station you're working", dxCall); return; }
    if (inRect(x, y, dxRstRect())) { showKeyboard(KT_RST, "Report to send ({RST})", dxRst); return; }
  }
  if (inRect(x, y, macroMapBtn())) { showHeard(); return; }
  if (inRect(x, y, macroTypeBtn()) && macroSet() == MS_FT) {
    ftEdit = !ftEdit;
    macroStatus[0] = 0;
    drawMacros();
    return;
  }
  if (inRect(x, y, macroTypeBtn())) {
    if (macroCanType()) showKeyboard(KT_MTEXT, String("Text to send in ") + curMode(), "");
    return;
  }
  int ms = macroSet();
  if (ms == MS_NONE || ms == MS_JS8) return;
  for (int i = 0; i < 8; i++)
    if (inRect(x, y, macroCell(i))) { onMacroCell(i); return; }
}

// ============================================================================
// CW zero-beat: tune the dial onto the signal the CW decoder is following
// ============================================================================
double zeroBeatHz() {
  float tone = cwToneHz;
  if (!cwOn || isnan(tone) || !rig.freq) return 0;
  double center = ddsHz > 0 ? (double)ddsHz : (double)rig.freq;
  return center + (S.inv ? -tone : tone);
}

void zeroBeat() {
  if (locked) return;
  if (!cwOn) {                                // first tap turns the decoder on
    cwOn = true;
    updateIqWanted();
    scopeReset = true;
    return;
  }
  double hz = zeroBeatHz();
  if (hz > 0) setFreq((uint32_t)(hz / 10 + 0.5) * 10);
}

// ============================================================================
// TX guard: SWR limit while transmitting, band check before a macro transmits
// ============================================================================
char guardMsg[40] = "";
uint32_t guardAt = 0;                         // declared early (drawSub shows the notice)

void guardNotice(const char* t) {
  strncpy(guardMsg, t, sizeof guardMsg - 1);
  guardMsg[sizeof guardMsg - 1] = 0;
  guardAt = millis();
  dSub = true;
}

// true if a transmission on the dial, in the current mode, stays inside the band plan
bool txInBand(char* why, int cap) {
  if (!S.bandGuard || !rig.freq) return true;
  int reg = S.bandPlan >= 2 ? S.bandPlan - 1 : regionFromGrid(myGrid);
  const BpSeg* t = reg == 1 ? BP_R1 : (reg == 2 ? BP_R2 : BP_R3);
  int lo = 0, hi = 0;
  if (!isCwMode()) passbandHz(lo, hi);       // the signal's width around the dial
  double f = (CTL[C_SPLIT].on && splitTxHz) ? splitTxHz : rig.freq;   // where we'd transmit
  if (bandPlanKind(t, f + lo) && bandPlanKind(t, f) && bandPlanKind(t, f + hi)) return true;
  snprintf(why, cap, "%.3f MHz: outside the band (Region %d)", f / 1e6, reg);
  return false;
}

// called before any transmitting macro or ANSWER; false (with a reason) to refuse
bool txAllowed(char* why, int cap) {
  if (!txInBand(why, cap)) return false;
  return true;
}

void swrGuardPoll() {
  static uint32_t overSince = 0;
  static bool tripped = false;
  if (guardAt && millis() - guardAt > 8000) { guardAt = 0; dSub = true; }
  if (!rig.ptt) { overSince = 0; tripped = false; return; }
  float lim = SWR_LIMIT[S.swrMax];
  if (!lim || tripped || rig.swr <= 0) return;
  if (rig.swr <= lim) { overSince = 0; return; }
  if (!overSince) { overSince = millis(); return; }
  if (millis() - overSince < 300) return;     // two readings over the limit
  tripped = true;
  macroStop();                                // stop whatever was sending
  webAudioPtt(false);
  if (!DEMO_MODE) rigSet("T 0");              // and drop PTT
  char t[40];
  snprintf(t, sizeof t, "SWR %.1f: TX STOPPED", rig.swr);
  guardNotice(t);
  setMacroStatus(t);
}

// ============================================================================
// Who heard me: a world map of PSK Reporter receivers, plus RBN skimmers
// ============================================================================
const int HEARD_FOOT_H = 30;
HeardRx heardSnap[HEARD_MAX];                 // one copy for drawing (the fetch runs on the other core)

int heardCopy() {
  portENTER_CRITICAL(&heardMux);
  int n = heardN;
  memcpy(heardSnap, heard, n * sizeof(HeardRx));
  portEXIT_CRITICAL(&heardMux);
  return n;
}

Rect heardMapRect() {
  int top = TITLE_H + 2, avail = L.H - top - HEARD_FOOT_H - 2;
  int w = L.W, h = w / 2;
  if (h > avail) { h = avail; w = h * 2; }
  Rect r = {(int16_t)((L.W - w) / 2), (int16_t)top, (int16_t)w, (int16_t)h};
  return r;
}

void heardToXY(const Rect& m, double lat, double lon, int& x, int& y) {
  x = m.x + (int)((lon + 180.0) * m.w / 360.0);
  y = m.y + (int)((90.0 - lat) * m.h / 180.0);
}

uint16_t snrColor(int snr) { return snr >= -5 ? C_GREEN : (snr >= -15 ? C_AMBER : C_RED); }

double gcKm(double la1, double lo1, double la2, double lo2) {
  const double d2r = M_PI / 180.0;
  double p1 = la1 * d2r, p2 = la2 * d2r, dl = (lo2 - lo1) * d2r;
  double a = sin((p2 - p1) / 2) * sin((p2 - p1) / 2) + cos(p1) * cos(p2) * sin(dl / 2) * sin(dl / 2);
  return 2 * 6371.0 * atan2(sqrt(a), sqrt(1 - a));
}

void drawHeardMap() {
  Rect m = heardMapRect();
  drawWorldMap(m, true);                         // with day and night

  int n = heardCopy();
  HeardRx* snap = heardSnap;
  int r = m.w >= 600 ? 3 : 2;
  for (int i = 0; i < n; i++) {                        // weakest first, so strong ones end on top
    int best = -1;
    for (int j = 0; j < n; j++) if (snap[j].hz != 1 && (best < 0 || snap[j].snr < snap[best].snr)) best = j;
    if (best < 0) break;
    HeardRx& h = snap[best];
    if (!isnan(h.lat)) {
      int x, y;
      heardToXY(m, h.lat, h.lon, x, y);
      tft.fillCircle(x, y, r, snrColor(h.snr));
      tft.drawCircle(x, y, r, C_BG);
    }
    h.hz = 1;                                          // drawn
  }
  double la, lo;
  if (gridToLatLon(myGrid, la, lo)) {                  // our own station
    int x, y;
    heardToXY(m, la, lo, x, y);
    tft.drawFastHLine(x - 5, y, 11, C_TEXT);
    tft.drawFastVLine(x, y - 5, 11, C_TEXT);
    tft.drawCircle(x, y, 3, th(rgb(253, 208, 3)));
  }
}

void drawHeardFooter() {
  int y = L.H - HEARD_FOOT_H;
  tft.fillRect(0, y, L.W, HEARD_FOOT_H, C_BG);
  tft.setTextDatum(ML_DATUM);
  int n = heardCopy();
  HeardRx* snap = heardSnap;
  HeardRx rb[RBN_HEARD_MAX];
  portENTER_CRITICAL(&heardMux);
  int nr = rbnHeardN;
  memcpy(rb, rbnHeard, nr * sizeof(HeardRx));
  portEXIT_CRITICAL(&heardMux);
  char line[120];
  double la, lo;
  bool me = gridToLatLon(myGrid, la, lo);
  int far = -1;
  double farKm = 0;
  for (int i = 0; i < n && me; i++) {
    if (isnan(snap[i].lat)) continue;
    double km = gcKm(la, lo, snap[i].lat, snap[i].lon);
    if (km > farKm) { farKm = km; far = i; }
  }
  if (far >= 0) {
    double d = S.miles ? farKm * 0.621371 : farKm;
    snprintf(line, sizeof line, "%d heard you   farthest %s %d %s (%d dB)", n, snap[far].call, (int)lround(d),
             S.miles ? "mi" : "km", snap[far].snr);
  } else {
    snprintf(line, sizeof line, "%s", heardStatus);
  }
  tft.setTextColor(n ? C_TEXT : C_DIM, C_BG);
  tft.drawString(fitText(line, L.W - 8, 1), 4, y + 8, 1);
  // second line: RBN skimmers that heard our CW, strongest first
  uint32_t now = millis();
  int o = 0;
  line[0] = 0;
  for (int k = 0; k < nr && o < 100; k++) {
    int best = -1;
    for (int j = 0; j < nr; j++)
      if (rb[j].hz && now - rb[j].ms < 1800000 && (best < 0 || rb[j].snr > rb[best].snr)) best = j;
    if (best < 0) break;
    o += snprintf(line + o, sizeof line - o, "%s%s %ddB", o ? "  " : "RBN: ", rb[best].call, rb[best].snr);
    rb[best].hz = 0;
  }
  if (!line[0]) snprintf(line, sizeof line, "%s", far >= 0 ? heardStatus : (S.cluster == 2 || S.cluster == 3 ?
                         "RBN: no skimmer has heard you yet" : "RBN: set Spot cluster to RBN to see CW skimmers"));
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString(fitText(line, L.W - 8, 1), 4, y + 21, 1);
}

// in portrait there is room under the map: the stations, farthest first
void drawHeardList() {
  Rect m = heardMapRect();
  int top = m.y + m.h + 6, bot = L.H - HEARD_FOOT_H - 2, rh = 12;
  if (bot - top < rh * 2) return;
  tft.fillRect(0, top - 2, L.W, bot - top + 2, C_BG);
  double la, lo;
  if (!gridToLatLon(myGrid, la, lo)) return;
  static float km[HEARD_MAX];
  int n = heardCopy();
  HeardRx* snap = heardSnap;
  for (int i = 0; i < n; i++) km[i] = isnan(snap[i].lat) ? -1 : gcKm(la, lo, snap[i].lat, snap[i].lon);
  int rows = (bot - top) / rh;
  tft.setTextDatum(TL_DATUM);
  for (int r = 0; r < rows; r++) {
    int best = -1;
    for (int j = 0; j < n; j++) if (km[j] >= 0 && (best < 0 || km[j] > km[best])) best = j;
    if (best < 0) break;
    char line[48];
    double d = S.miles ? km[best] * 0.621371 : km[best];
    snprintf(line, sizeof line, "%-10s %6d %s %4d dB %s", snap[best].call, (int)lround(d), S.miles ? "mi" : "km",
             snap[best].snr, snap[best].mode);
    tft.setTextColor(snrColor(snap[best].snr), C_BG);
    tft.drawString(line, 6, top + r * rh, 1);
    km[best] = -1;
  }
}

void drawHeard() {
  heardDirty = false;
  drawHeardMap();
  drawHeardList();
  drawHeardFooter();
}

void showHeard() {
  screen = SCR_HEARD;
  panelCtl = -1;
  tft.fillScreen(C_BG);
  drawTitleBar("Heard me", "Close", "Update");
  if (!heardAt) heardWant = true;              // first visit: ask right away
  drawHeard();
}

void onHeardPress(int x, int y) {
  if (y >= TITLE_H) return;
  if (x < 72) showMain();
  else if (x > L.W - 72) { heardWant = true; setHeardStatus("update requested"); drawHeardFooter(); }
}

void demoHeard() {
  const struct { const char* call; const char* grid; int snr; } D[] = {
    {"DL1ABC", "JO62QM", -14}, {"G4HIJ", "IO91WM", -9}, {"VK2DEF", "QF56OD", -21}, {"JA1QRZ", "PM95VQ", -17},
    {"K1ABC", "FN42AX", 4}, {"W6XYZ", "CM87UX", -3}, {"PY2AA", "GG66RM", -12}, {"ZS6CCY", "KG44DE", -19},
    {"KH6LC", "BL11AQ", -15}, {"EA8ZZ", "IL18AA", -6}, {"VE3NEA", "FN03GV", 2}, {"LU1XX", "GF05TJ", -11}};
  heardN = 0;
  for (auto& d : D) {
    HeardRx& h = heard[heardN++];
    strcpy(h.call, d.call);
    double la, lo;
    gridToLatLon(d.grid, la, lo);
    h.lat = la; h.lon = lo; h.snr = d.snr; h.hz = 14075000; h.ms = millis();
    strcpy(h.mode, "FT8");
  }
  rbnHeardMe("W3LPL-#", 14025.0, 24);
  rbnHeardMe("K9LC-#", 14025.0, 18);
  rbnHeardMe("DK8NE-#", 14025.0, 7);
  heardAt = millis();
  setHeardStatus("demo data");
}

// ============================================================================
// Memory channels: 24 frequency + mode memories kept on the display
// ============================================================================
const int MEM_N = 24, MEM_PER_PAGE = 12, MEM_BOT_H = 34;
MemChan mem[MEM_N];
int memPage = 0;
int memAction = 0;                            // 0 recall, 1 store, 2 rename, 3 delete
int memEditIdx = -1;

void loadMems() {
  prefs.begin("jesdr", true);
  size_t n = prefs.getBytes("mem", mem, sizeof mem);
  prefs.end();
  if (n != sizeof mem) memset(mem, 0, sizeof mem);
  for (auto& m : mem) { m.mode[sizeof m.mode - 1] = 0; m.name[sizeof m.name - 1] = 0; }
}

void saveMems() {
  prefs.begin("jesdr", false);
  prefs.putBytes("mem", mem, sizeof mem);
  prefs.end();
}

const char* bandName(uint32_t hz) {
  for (int i = 0; i < NBANDS; i++) if (hz >= BANDS[i].lo && hz <= BANDS[i].hi) return BANDS[i].name;
  return nullptr;
}

String khzText(uint32_t hz) {                // 14074000 -> "14074.0" (kHz)
  char b[16];
  snprintf(b, sizeof b, "%lu.%lu", (unsigned long)(hz / 1000), (unsigned long)(hz % 1000 / 100));
  return String(b);
}

Rect memCell(int i) {
  int cols = L.portrait ? 2 : 4, rows = L.portrait ? 6 : 3;
  int top = TITLE_H + 4, bot = L.H - MEM_BOT_H - 4;
  int cw = (L.W - 4) / cols, ch = (bot - top) / rows;
  Rect r = {(int16_t)(2 + (i % cols) * cw + 1), (int16_t)(top + (i / cols) * ch + 1), (int16_t)(cw - 2), (int16_t)(ch - 2)};
  return r;
}

Rect memBtn(int k) {                          // STORE, RENAME, DELETE, page
  int w = (L.W - 10) / 4;
  Rect r = {(int16_t)(2 + k * (w + 2)), (int16_t)(L.H - MEM_BOT_H), (int16_t)w, (int16_t)(MEM_BOT_H - 2)};
  return r;
}

void drawMem() {
  tft.fillScreen(C_BG);
  static const char* HINT[4] = {"tap a memory to tune it", "tap a slot to store %s", "tap a memory to rename it",
                                "tap a memory to delete it"};
  char hint[64];
  snprintf(hint, sizeof hint, HINT[memAction], (khzText(rig.freq) + " " + curMode()).c_str());
  drawTitleBar("Memories", "Close", nullptr);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(memAction ? C_AMBER : C_DIM, C_PANEL);
  tft.drawString(fitText(hint, L.W - 150, 1), L.W / 2, 27, 1);
  for (int i = 0; i < MEM_PER_PAGE; i++) {
    int idx = memPage * MEM_PER_PAGE + i;
    const MemChan& m = mem[idx];
    Rect r = memCell(i);
    bool cur = m.hz && m.hz == rig.freq;
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, m.hz ? C_PANEL : C_BG);
    uint16_t edge = memAction == 1 ? C_AMBER : (memAction == 3 && m.hz ? C_RED : (cur ? C_GREEN : C_EDGE));
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, edge);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(C_DIM, m.hz ? C_PANEL : C_BG);
    tft.drawString(String(idx + 1), r.x + 4, r.y + 3, 1);
    tft.setTextDatum(MC_DATUM);
    if (!m.hz) {
      tft.setTextColor(C_EDGE, C_BG);
      tft.drawString("empty", r.x + r.w / 2, r.y + r.h / 2, 1);
      continue;
    }
    tft.setTextColor(C_TEXT, C_PANEL);
    tft.drawString(fitText(m.name, r.w - 8, 2), r.x + r.w / 2, r.y + r.h / 2 - 7, 2);
    tft.setTextColor(C_ACCENT, C_PANEL);
    tft.drawString(fitText(khzText(m.hz) + " " + m.mode, r.w - 6, 1), r.x + r.w / 2, r.y + r.h / 2 + 10, 1);
  }
  static const char* BL[3] = {"STORE", "RENAME", "DELETE"};
  for (int k = 0; k < 4; k++) {
    Rect b = memBtn(k);
    bool on = k < 3 && memAction == k + 1;
    uint16_t col = k == 2 ? C_RED : C_ACCENT;
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 5, on ? col : C_PANEL);
    tft.drawRoundRect(b.x, b.y, b.w, b.h, 5, col);
    tft.setTextColor(on ? C_BG : col, on ? col : C_PANEL);
    char t[12];
    if (k < 3) snprintf(t, sizeof t, "%s", BL[k]);
    else snprintf(t, sizeof t, "PAGE %d/2", memPage + 1);
    tft.drawString(t, b.x + b.w / 2, b.y + b.h / 2, b.w >= 70 ? 2 : 1);
  }
}

void showMem() {
  screen = SCR_MEM;
  panelCtl = -1;
  drawMem();
}

void onMemPress(int x, int y) {
  if (y < TITLE_H) { if (x < 72) { memAction = 0; showMain(); } return; }
  for (int k = 0; k < 4; k++) {
    if (!inRect(x, y, memBtn(k))) continue;
    if (k == 3) memPage ^= 1;
    else memAction = memAction == k + 1 ? 0 : k + 1;
    drawMem();
    return;
  }
  for (int i = 0; i < MEM_PER_PAGE; i++) {
    if (!inRect(x, y, memCell(i))) continue;
    int idx = memPage * MEM_PER_PAGE + i;
    MemChan& m = mem[idx];
    switch (memAction) {
      case 0:                                  // recall
        if (!m.hz || locked) return;
        setFreq(m.hz);
        if (m.mode[0] && strcmp(m.mode, curMode())) setMode(m.mode);
        showMain();
        return;
      case 1: {                                // store the current frequency and mode
        if (!rig.freq) return;
        m.hz = rig.freq;
        strncpy(m.mode, curMode(), sizeof m.mode - 1);
        m.mode[sizeof m.mode - 1] = 0;
        const char* b = bandName(m.hz);
        char def[14];
        snprintf(def, sizeof def, "%s %s", b ? b : "", m.mode);
        strncpy(m.name, b ? def : khzText(m.hz).c_str(), sizeof m.name - 1);
        m.name[sizeof m.name - 1] = 0;
        saveMems();
        memAction = 0;
        memEditIdx = idx;
        showKeyboard(KT_MEMNAME, "Name for memory " + String(idx + 1) + " (up to 13 characters)", m.name);
        return;
      }
      case 2:
        if (!m.hz) return;
        memEditIdx = idx;
        showKeyboard(KT_MEMNAME, "Name for memory " + String(idx + 1) + " (up to 13 characters)", m.name);
        return;
      case 3:
        if (!m.hz) return;
        m.hz = 0;
        m.name[0] = m.mode[0] = 0;
        saveMems();
        drawMem();
        return;
    }
  }
}

// ============================================================================
// Spot list: every current spot near the band, tap one to tune (and set its mode)
// ============================================================================
const int SPL_BOT_H = 34, SPL_ROW_H = 20;
int splPage = 0;
bool splByAge = false;
uint32_t splGen = 0, splDrawn = 0;
Spot* const splRows = spotScratch;          // shared with the spectrum labels
int splN = 0;

int splPerPage() { return max(1, (L.H - TITLE_H - SPL_BOT_H - 6) / SPL_ROW_H); }

Rect splBtn(int k) {                          // prev, next
  int w = L.portrait ? 56 : 70;
  Rect r = {(int16_t)(k ? L.W - w - 2 : 2), (int16_t)(L.H - SPL_BOT_H), (int16_t)w, (int16_t)(SPL_BOT_H - 2)};
  return r;
}

uint16_t spotColor(uint8_t src) {
  return th(src == SP_POTA ? rgb(90, 225, 125) : (src == SP_CLUSTER ? rgb(110, 205, 255) : rgb(200, 205, 215)));
}

void drawSpotList() {
  splDrawn = millis();
  splGen = spotGen;
  splN = spotSnapshot(splRows);
  for (int i = 1; i < splN; i++) {            // sort: by frequency, or newest first
    Spot t = splRows[i];
    int j = i - 1;
    while (j >= 0 && (splByAge ? splRows[j].ms < t.ms : splRows[j].hz > t.hz)) { splRows[j + 1] = splRows[j]; j--; }
    splRows[j + 1] = t;
  }
  int per = splPerPage(), pages = max(1, (splN + per - 1) / per);
  if (splPage >= pages) splPage = pages - 1;
  tft.fillScreen(C_BG);
  drawTitleBar("Spots", "Close", splByAge ? "By freq" : "Newest");
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_PANEL);
  tft.drawString(fitText(splByAge ? "newest first" : "by frequency", L.W - 150, 1), L.W / 2, 27, 1);
  int top = TITLE_H + 4;
  if (!splN) {
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(!S.pota && !S.cluster ? "Spots are off: SETUP > POTA spots / Spot cluster"
                                         : "No spots near this band yet", L.W / 2, (top + L.H - SPL_BOT_H) / 2, 1);
  }
  uint32_t now = millis();
  bool wide = L.W >= 300;
  for (int r = 0; r < per; r++) {
    int i = splPage * per + r;
    if (i >= splN) break;
    const Spot& sp = splRows[i];
    int y = top + r * SPL_ROW_H;
    if (r & 1) tft.fillRect(0, y, L.W, SPL_ROW_H, C_PANEL);
    uint16_t bg = (r & 1) ? C_PANEL : C_BG;
    int cy = y + SPL_ROW_H / 2;
    char f[16];
    snprintf(f, sizeof f, "%lu.%lu", (unsigned long)(sp.hz / 1000), (unsigned long)(sp.hz % 1000 / 100));
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(sp.hz == rig.freq ? C_GREEN : C_TEXT, bg);
    tft.drawString(f, 4, cy, 2);
    tft.setTextColor(spotColor(sp.src), bg);
    tft.drawString(sp.call, wide ? 76 : 66, cy, 2);
    char extra[24];
    bool dup = sp.mode[0] && !strncasecmp(sp.info, sp.mode, strlen(sp.mode));   // "FT8 -12dB" already says FT8
    if (dup) snprintf(extra, sizeof extra, "%s", sp.info);
    else snprintf(extra, sizeof extra, "%s%s%s", sp.mode, sp.mode[0] && sp.info[0] ? " " : "", sp.info);
    int ex = wide ? 170 : 150;
    char age[8];
    uint32_t mins = (now - sp.ms) / 60000;
    snprintf(age, sizeof age, "%lum", (unsigned long)mins);
    int aw = textW(tft, age, 1) + 6;
    tft.setTextColor(sp.txHz ? C_AMBER : C_DIM, bg);        // amber: tapping sets split
    tft.drawString(fitText(extra, L.W - ex - aw - 4, 1), ex, cy, 1);
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(C_DIM, bg);
    tft.drawString(age, L.W - 4, cy, 1);
  }
  for (int k = 0; k < 2; k++) {
    Rect b = splBtn(k);
    bool en = k ? splPage < pages - 1 : splPage > 0;
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 5, C_PANEL);
    tft.drawRoundRect(b.x, b.y, b.w, b.h, 5, en ? C_ACCENT : C_GRID);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(en ? C_ACCENT : C_EDGE, C_PANEL);
    tft.drawString(k ? "NEXT" : "PREV", b.x + b.w / 2, b.y + b.h / 2, 2);
  }
  char t[48];
  snprintf(t, sizeof t, "%d spots   page %d/%d", splN, splPage + 1, pages);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString(t, L.W / 2, L.H - SPL_BOT_H / 2 - 1, 1);
}

void showSpotList() {
  screen = SCR_SPOTS;
  panelCtl = -1;
  splPage = 0;
  drawSpotList();
}

// jeSDR mode for a spot's mode text, or nullptr to leave the mode alone
const char* spotModeFor(const Spot& sp) {
  const char* m = sp.mode;
  if (!strcasecmp(m, "CW")) return "CW";
  if (!strcasecmp(m, "SSB") || !strcasecmp(m, "USB") || !strcasecmp(m, "LSB")) return sp.hz < 10000000 ? "LSB" : "USB";
  if (!strcasecmp(m, "FT8")) return "FT8";
  if (!strcasecmp(m, "FT4")) return "FT4";
  if (!strcasecmp(m, "AM")) return "AM";
  return nullptr;
}

void onSpotListPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) showMain();
    else if (x > L.W - 72) { splByAge = !splByAge; splPage = 0; drawSpotList(); }
    return;
  }
  for (int k = 0; k < 2; k++) {
    if (!inRect(x, y, splBtn(k))) continue;
    int per = splPerPage(), pages = max(1, (splN + per - 1) / per);
    if (k && splPage < pages - 1) splPage++;
    if (!k && splPage > 0) splPage--;
    drawSpotList();
    return;
  }
  int r = (y - TITLE_H - 4) / SPL_ROW_H, i = splPage * splPerPage() + r;
  if (r < 0 || r >= splPerPage() || i >= splN || locked) return;
  const Spot& sp = splRows[i];
  tuneToSpot(sp.hz, sp.txHz);
  const char* m = spotModeFor(sp);
  if (m && strcmp(m, curMode())) setMode(m);
  showMain();
}

// ============================================================================
// Over-the-air updates from the GitHub Pages site (OTA_BASE in config.h)
// ============================================================================
volatile int otaState = OTA_IDLE;
char otaRemote[32] = "";
char otaMsg[48] = "";
uint32_t otaArmedAt = 0;
uint32_t wifiUpAt = 0;

bool otaSupported() { return PIOENV[0] && esp_ota_get_next_update_partition(nullptr) != nullptr; }

void otaSetState(int st, const char* msg) {
  otaState = st;
  if (msg) { strncpy(otaMsg, msg, sizeof otaMsg - 1); otaMsg[sizeof otaMsg - 1] = 0; }
  otaDirty = true;
}

// runs on core 0 (spot task): asked for, or once about a minute after Wi-Fi comes up
bool otaLowMem() { return lowMem(); }

void otaPollCheck() {
  static bool autoDone = false;
  if (!wifiUpAt) wifiUpAt = millis();
  if (otaLowMem()) return;                      // checked from loop() instead: see otaCheckLowMem()
  bool autoNow = !autoDone && millis() - wifiUpAt > 60000;
  if (!otaCheckReq && !autoNow) return;
  autoDone = true;
  otaCheckReq = false;
  if (!otaSupported() || otaState == OTA_RUNNING) return;
  otaSetState(OTA_CHECKING, "checking...");
  if (!tlsBegin("update check")) { otaSetState(OTA_FAIL, "not enough free memory, try again"); return; }
  otaFetchVersion();
  tlsEnd();
}

// Boards without PSRAM: HTTPS only fits with the screen buffers and the IQ stream out of the
// way, and freeing the 52 KB waterfall buffer while running risks never getting it back in one
// piece. So these boards restart into a short update mode that has only Wi-Fi running, check
// (or install), and restart normally with the result. RTC memory carries it across restarts.
RTC_NOINIT_ATTR uint32_t maintMagic;
RTC_NOINIT_ATTR uint32_t maintArg;
RTC_NOINIT_ATTR char maintRemote[32];
RTC_NOINIT_ATTR char maintMsg[48];
const uint32_t MAINT_CHECK = 0x4A534331, MAINT_INSTALL = 0x4A534932, MAINT_RESULT = 0x4A535233;
bool otaAutoTried = false;
bool maintShowSetup = false;

void maintRestart(uint32_t what, const char* line) {
  strncpy(maintRemote, otaRemote, sizeof maintRemote - 1);
  maintRemote[sizeof maintRemote - 1] = 0;
  maintMagic = what;
  splash(line);
  delay(600);
  ESP.restart();
}

void otaCheckLowMem() {
  otaCheckReq = false;
  otaAutoTried = true;
  if (!otaSupported() || otaState == OTA_RUNNING || WiFi.status() != WL_CONNECTED) return;
  maintRestart(MAINT_CHECK, "Restarting to check for updates");
}

// called from setup() before anything else is started; never returns
void runMaintenance(uint32_t what) {
  bool install = what == MAINT_INSTALL;
  maintMagic = 0;
  memReport("update mode");
  splash(install ? "Firmware update: connecting to Wi-Fi" : "Checking for updates: connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(S.ssid.c_str(), S.pass.c_str());
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) delay(100);
  if (WiFi.status() != WL_CONNECTED) otaSetState(OTA_FAIL, "no Wi-Fi for the update check");
  else if (!install) {
    splash("Checking for updates...");
    otaFetchVersion();
  } else {
    strncpy(otaRemote, maintRemote, sizeof otaRemote - 1);
    otaRemote[sizeof otaRemote - 1] = 0;
    otaState = OTA_AVAIL;
    otaInstall();                               // restarts by itself when the update succeeds
  }
  maintArg = otaState == OTA_RUNNING ? OTA_FAIL : otaState;
  strncpy(maintRemote, otaRemote, sizeof maintRemote - 1);
  maintRemote[sizeof maintRemote - 1] = 0;
  strncpy(maintMsg, otaMsg, sizeof maintMsg - 1);
  maintMsg[sizeof maintMsg - 1] = 0;
  maintMagic = MAINT_RESULT;
  splash(otaState == OTA_AVAIL ? "Update available, restarting" : "Done, restarting");
  delay(800);
  ESP.restart();
}

// called early in setup(): pick up a result from the update mode
void maintTakeResult() {
  if (maintMagic != MAINT_RESULT) return;
  maintMagic = 0;
  otaState = maintArg <= OTA_FAIL ? (int)maintArg : OTA_FAIL;
  maintRemote[sizeof maintRemote - 1] = 0;
  maintMsg[sizeof maintMsg - 1] = 0;
  strcpy(otaRemote, maintRemote);
  strcpy(otaMsg, maintMsg);
  otaAutoTried = true;
  maintShowSetup = true;
}

void otaFetchVersion() {
  WiFiClientSecure c;
  c.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(c, OTA_BASE "version.json")) { otaSetState(OTA_FAIL, "can't reach the update site"); return; }
  int code = http.GET();
  if (code != 200) {
    http.end();
    char t[48];
    snprintf(t, sizeof t, "update site answered %d", code);
    otaSetState(OTA_FAIL, t);
    return;
  }
  String body = http.getString();
  http.end();
  int v = body.indexOf("\"version\"");
  int q1 = v >= 0 ? body.indexOf('"', body.indexOf(':', v) + 1) : -1;
  int q2 = q1 >= 0 ? body.indexOf('"', q1 + 1) : -1;
  if (q2 < 0) { otaSetState(OTA_FAIL, "no version on the update site"); return; }
  String remote = body.substring(q1 + 1, q2);
  if (body.indexOf(String("\"env\": \"") + PIOENV + "\"") < 0) {
    otaSetState(OTA_FAIL, "this board isn't on the update site");
    return;
  }
  strncpy(otaRemote, remote.c_str(), sizeof otaRemote - 1);
  otaRemote[sizeof otaRemote - 1] = 0;
  if (remote == FW_VERSION) otaSetState(OTA_CURRENT, "up to date");
  else otaSetState(OTA_AVAIL, "update available");
}

void otaDrawProgress(int pct, const char* line) {
  int w = L.W - 40, x = 20, y = L.H / 2;
  tft.fillRect(x, y - 30, w, 22, C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString(line, L.W / 2, y - 18, 2);
  tft.drawRoundRect(x, y, w, 18, 4, C_ACCENT);
  if (pct > 0) tft.fillRoundRect(x + 2, y + 2, (w - 4) * pct / 100, 14, 3, C_ACCENT);
}

// runs in loop(): blocks while downloading, then restarts on success
void otaInstall() {
  if (otaState != OTA_AVAIL) return;
  otaSetState(OTA_RUNNING, "installing");
  screen = SCR_OTA;
  tft.fillScreen(C_BG);
  drawTitleBar("Firmware update", nullptr, nullptr);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_DIM, C_BG);
  char t[64];
  snprintf(t, sizeof t, "v%s  ->  v%s", FW_VERSION, otaRemote);
  tft.drawString(t, L.W / 2, TITLE_H + 24, 2);
  tft.drawString("Keep the display powered", L.W / 2, L.H - 30, 1);
  otaDrawProgress(0, "downloading");
  tlsTryLock(15000);                            // let a spot request that's under way finish
  updateMemory(true);                           // the main screen isn't showing: give its memory to TLS
  memReport("update install");
  WiFiClientSecure c;
  c.setInsecure();
  c.setTimeout(20);
  httpUpdate.rebootOnUpdate(false);
  httpUpdate.onProgress([](int cur, int total) {
    static int last = -1;
    int pct = total > 0 ? (int)((int64_t)cur * 100 / total) : 0;
    if (pct != last) { last = pct; char b[24]; snprintf(b, sizeof b, "installing %d%%", pct); otaDrawProgress(pct, b); }
  });
  String url = String(OTA_BASE) + "jesdr-cyd-" + PIOENV + "-ota.bin";
  t_httpUpdate_return r = httpUpdate.update(c, url);
  if (r == HTTP_UPDATE_OK) {
    otaDrawProgress(100, "done, restarting");
    delay(1500);
    ESP.restart();
  }
  snprintf(t, sizeof t, "failed: %s", httpUpdate.getLastErrorString().c_str());
  otaSetState(OTA_FAIL, t);
  otaDrawProgress(0, "update failed");
  tft.setTextColor(C_AMBER, C_BG);
  tft.drawString(fitText(t, L.W - 10, 1), L.W / 2, L.H / 2 + 34, 1);
  delay(3000);
  updateMemory(false);
  tlsUnlock();
  showSetup();
}

String otaRowText() {
  String v = String("v") + FW_VERSION;
  if (!otaSupported()) return v + " (USB updates)";
  switch (otaState) {
    case OTA_CHECKING: return v + "  checking...";
    case OTA_CURRENT:  return v + "  up to date";
    case OTA_AVAIL:
      if (otaArmedAt && millis() - otaArmedAt < 5000) return "tap again: install v" + String(otaRemote);
      return "update to v" + String(otaRemote);
    case OTA_FAIL:     return String(otaMsg);
    case OTA_RUNNING:  return "installing...";
  }
  return v + (otaLowMem() ? "  tap to check (restarts)" : "  tap to check");
}

// ============================================================================
// Backlight: brightness, and dimming after a while without a touch
// ============================================================================
const uint8_t DIM_LEVEL = 12;                 // dimmed backlight, out of 255
uint32_t lastActivity = 0;
bool dimmed = false;
volatile bool themeDirty = false;
volatile bool relayoutDirty = false;            // the screen's layout changed (the PTT button)

uint8_t brightLevel() { return (uint8_t)(BRIGHT_PCT[S.bright] * 255 / 100); }

void wakeScreen() {
  lastActivity = millis();
  if (dimmed) { dimmed = false; halSetBrightness(brightLevel()); }
}

void dimPoll() {
  static bool wasTx = false;
  if (rig.ptt && !wasTx) wakeScreen();        // transmitting: show the meter and SWR
  wasTx = rig.ptt;
  if (!S.dim || dimmed || rig.ptt || screen == SCR_CAL || screen == SCR_OTA) return;
  if (millis() - lastActivity > DIM_MIN[S.dim] * 60000UL) {
    dimmed = true;
    halSetBrightness(DIM_LEVEL < brightLevel() ? DIM_LEVEL : brightLevel());
  }
}

// ============================================================================
// Sun position and the world map with day and night (the grayline)
// ============================================================================
// Subsolar point now, from the Astronomical Almanac's low-precision formulas (good to
// better than a degree, plenty for a map).
bool sunPos(double& lat, double& lon) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;            // no clock yet
  const double R = M_PI / 180.0;
  double d = (now - 946728000.0) / 86400.0;      // days since 2000-01-01 12:00 UTC
  double g = fmod(357.529 + 0.98560028 * d, 360.0) * R;
  double q = fmod(280.459 + 0.98564736 * d, 360.0);
  double lam = (q + 1.915 * sin(g) + 0.020 * sin(2 * g)) * R;
  double e = (23.439 - 0.00000036 * d) * R;
  double ra = atan2(cos(e) * sin(lam), cos(lam)) / R;
  double gmst = fmod(280.46061837 + 360.98564736629 * d, 360.0);
  lat = asin(sin(e) * sin(lam)) / R;
  lon = fmod(ra - gmst + 540.0, 360.0) - 180.0;
  if (lon < -180) lon += 360;
  return true;
}

// sine of the sun's elevation at a place (> 0 day, below -0.105 = more than 6 degrees down)
double sunSinElev(double lat, double lon, double slat, double slon) {
  const double R = M_PI / 180.0;
  return sin(lat * R) * sin(slat * R) + cos(lat * R) * cos(slat * R) * cos((lon - slon) * R);
}

void drawWorldMap(const Rect& m, bool shade) {
  // [0] day, [1] twilight (sun up to 6 degrees down), [2] night; sea then land
  uint16_t pal[3][2];
  if (nightTheme) {
    uint16_t P[3][2] = {{rgb(18, 3, 2), rgb(64, 14, 10)}, {rgb(12, 2, 2), rgb(44, 10, 7)}, {rgb(7, 1, 1), rgb(28, 6, 4)}};
    memcpy(pal, P, sizeof pal);
  } else {
    uint16_t P[3][2] = {{rgb(16, 26, 38), rgb(52, 70, 88)}, {rgb(9, 14, 22), rgb(32, 43, 56)}, {rgb(3, 5, 9), rgb(17, 23, 31)}};
    memcpy(pal, P, sizeof pal);
  }
  double slat = 0, slon = 0;
  bool sun = shade && sunPos(slat, slon);
  const double R = M_PI / 180.0;
  float* colCos = sun ? (float*)malloc(m.w * sizeof(float)) : nullptr;   // freed below
  if (colCos) for (int px = 0; px < m.w; px++) colCos[px] = cosf((float)(((px + 0.5) * 360.0 / m.w - 180.0 - slon) * R));
  float sd = sinf(slat * R), cd = cosf(slat * R);
  for (int py = 0; py < m.h; py++) {
    int li = py * WORLD_H / m.h;
    float phi = (float)((90.0 - (py + 0.5) * 180.0 / m.h) * R);
    float sp = sinf(phi) * sd, cp = cosf(phi) * cd;
    int runX = 0;
    uint16_t runC = 0;
    for (int px = 0; px <= m.w; px++) {
      uint16_t c = 0;
      if (px < m.w) {
        int lit = 0;
        if (colCos) {
          float se = sp + cp * colCos[px];
          lit = se > 0 ? 0 : (se > -0.105f ? 1 : 2);
        }
        c = pal[lit][worldLand(px * WORLD_W / m.w, li) ? 1 : 0];
      }
      if (px == 0) { runC = c; continue; }
      if (px == m.w || c != runC) {
        tft.drawFastHLine(m.x + runX, m.y + py, px - runX, runC);
        runX = px;
        runC = c;
      }
    }
  }
  free(colCos);
  for (int lon = -150; lon < 180; lon += 30) {          // graticule, 30 degrees
    int x = m.x + (lon + 180) * m.w / 360;
    for (int y = m.y; y < m.y + m.h; y += 3) tft.drawPixel(x, y, C_GRID);
  }
  for (int lat = -60; lat <= 60; lat += 30) {
    int y = m.y + (90 - lat) * m.h / 180;
    for (int x = m.x; x < m.x + m.w; x += 3) tft.drawPixel(x, y, C_GRID);
  }
  tft.drawRect(m.x, m.y, m.w, m.h, C_EDGE);
  if (sun) {                                            // the sun, overhead here
    int x, y;
    heardToXY(m, slat, slon, x, y);
    int r = m.w >= 400 ? 5 : 4;
    tft.fillCircle(x, y, r, nightTheme ? rgb(255, 150, 40) : rgb(253, 208, 3));
    tft.drawCircle(x, y, r + 2, nightTheme ? rgb(150, 70, 20) : rgb(160, 130, 20));
  }
}

// ============================================================================
// Solar and band conditions from hamqsl.com (N0NBH), every 30 minutes
// ============================================================================
SolarData solar = {};
portMUX_TYPE solarMux = portMUX_INITIALIZER_UNLOCKED;
volatile bool solarWant = false, solarDirty = false;
char solarStatus[72] = "";
const char* const SOLAR_BANDS[4] = {"80m-40m", "30m-20m", "17m-15m", "12m-10m"};

void demoSolar() {
  SolarData d = {};
  d.ok = true; d.sfi = 162; d.ssn = 118; d.a = 9; d.k = 2;
  strcpy(d.xray, "C1.4"); strcpy(d.noise, "S2-S3"); strcpy(d.updated, "07 Dec 2026 1400 GMT");
  uint8_t B[4][2] = {{2, 3}, {3, 3}, {3, 2}, {2, 1}};
  memcpy(d.band, B, sizeof B);
  solar = d;
}

bool solarSnap(SolarData& out) {
  portENTER_CRITICAL(&solarMux);
  out = solar;
  portEXIT_CRITICAL(&solarMux);
  return out.ok;
}

void setSolarStatus(const char* t) {
  portENTER_CRITICAL(&solarMux);
  strncpy(solarStatus, t, sizeof solarStatus - 1);
  solarStatus[sizeof solarStatus - 1] = 0;
  portEXIT_CRITICAL(&solarMux);
}

// core 0 (spot task). Plain HTTP on the boards without PSRAM (see lowMem()).
bool solarFetch() {
  bool tls = !lowMem();
  if (tls && !tlsBegin("solar")) { setSolarStatus("not enough free memory right now"); return false; }
  WiFiClient plain;
  WiFiClientSecure sec;
  sec.setInsecure();
  Client& c = tls ? (Client&)sec : (Client&)plain;
  c.setTimeout(8);
  bool ok = false;
  if (!c.connect("www.hamqsl.com", tls ? 443 : 80)) setSolarStatus("can't reach hamqsl.com");
  else {
    c.print("GET /solarxml.php HTTP/1.0\r\nHost: www.hamqsl.com\r\nUser-Agent: jeSDR-Companion-Display\r\n"
            "Connection: close\r\n\r\n");
    uint32_t t0 = millis();
    int st = httpHeaders(c, t0, 10000);
    if (st != 200) {
      char t[72];
      if (!tls && st >= 300 && st < 400) snprintf(t, sizeof t, "hamqsl.com wants HTTPS, which this board can't fit");
      else snprintf(t, sizeof t, "hamqsl.com answered %d", st);
      setSolarStatus(t);
    } else {
      SolarData d = {};
      char tag[64], text[28], bandName[12] = "", bandTime[8] = "";
      int tl = 0, xl = 0;
      bool inTag = false;
      while (millis() - t0 < 15000) {
        if (!c.available()) { if (!c.connected()) break; vTaskDelay(pdMS_TO_TICKS(5)); continue; }
        char ch = c.read();
        if (!inTag) {
          if (ch == '<') { inTag = true; tl = 0; text[xl] = 0; }
          else if (xl < (int)sizeof text - 1 && (xl || (ch != ' ' && ch != '\n' && ch != '\r' && ch != '\t'))) text[xl++] = ch;
          continue;
        }
        if (ch != '>') { if (tl < (int)sizeof tag - 1) tag[tl++] = ch; continue; }
        inTag = false;
        tag[tl] = 0;
        while (xl && (text[xl - 1] == ' ' || text[xl - 1] == '\n' || text[xl - 1] == '\r')) text[--xl] = 0;
        if (tag[0] == '/') {                     // closing tag: store what it held
          const char* n = tag + 1;
          if (!strcmp(n, "solarflux")) d.sfi = atoi(text);
          else if (!strcmp(n, "sunspots")) d.ssn = atoi(text);
          else if (!strcmp(n, "aindex")) d.a = atoi(text);
          else if (!strcmp(n, "kindex")) { d.k = atoi(text); d.ok = true; }
          else if (!strcmp(n, "xray")) { strncpy(d.xray, text, sizeof d.xray - 1); }
          else if (!strcmp(n, "signalnoise")) { strncpy(d.noise, text, sizeof d.noise - 1); }
          else if (!strcmp(n, "updated")) { strncpy(d.updated, text, sizeof d.updated - 1); }
          else if (!strcmp(n, "band")) {
            int bi = -1;
            for (int i = 0; i < 4; i++) if (!strcmp(bandName, SOLAR_BANDS[i])) bi = i;
            int ti = !strcmp(bandTime, "day") ? 0 : (!strcmp(bandTime, "night") ? 1 : -1);
            if (bi >= 0 && ti >= 0) d.band[bi][ti] = !strcasecmp(text, "Good") ? 3 : (!strcasecmp(text, "Fair") ? 2 : (!strcasecmp(text, "Poor") ? 1 : 0));
          }
        } else if (!strncmp(tag, "band ", 5)) {  // <band name="80m-40m" time="day">
          const char* a = strstr(tag, "name=\"");
          const char* b = strstr(tag, "time=\"");
          bandName[0] = bandTime[0] = 0;
          if (a) sscanf(a + 6, "%11[^\"]", bandName);
          if (b) sscanf(b + 6, "%7[^\"]", bandTime);
        }
        xl = 0;
        text[0] = 0;
      }
      if (d.ok) {
        portENTER_CRITICAL(&solarMux);
        solar = d;
        portEXIT_CRITICAL(&solarMux);
        setSolarStatus("");
        ok = true;
      } else setSolarStatus("hamqsl.com sent nothing usable");
    }
  }
  c.stop();
  if (tls) tlsEnd();
  return ok;
}

// ============================================================================
// Conditions screen: grayline map, solar numbers and band ratings (tap the clock)
// ============================================================================
uint32_t condDrawn = 0;

void drawCond() {
  condDrawn = millis();
  solarDirty = false;
  tft.fillScreen(C_BG);
  drawTitleBar("Conditions", "Close", "Refresh");
  SolarData sd;
  bool have = solarSnap(sd);
  char st[72];
  portENTER_CRITICAL(&solarMux);
  strcpy(st, solarStatus);
  portEXIT_CRITICAL(&solarMux);

  // the map: left two thirds in landscape, full width in portrait
  int top = TITLE_H + 4;
  Rect m;
  if (L.portrait) { int w = L.W - 4; m = {2, (int16_t)top, (int16_t)w, (int16_t)(w / 2)}; }
  else {
    int w = (L.W * 5 / 8) & ~1;
    int maxH = L.H - top - 6 - 5 * 15 - 14;     // leave room for the band table and the footer
    if (w / 2 > maxH) w = maxH * 2;
    m = {2, (int16_t)top, (int16_t)w, (int16_t)(w / 2)};
  }
  drawWorldMap(m, true);

  double la, lo, slat, slon;
  bool me = gridToLatLon(myGrid, la, lo);
  bool sun = sunPos(slat, slon);
  int lit = -1;                                  // our station: 0 day, 1 grayline, 2 night
  if (me) {
    int x, y;
    heardToXY(m, la, lo, x, y);
    tft.drawFastHLine(x - 5, y, 11, C_TEXT);
    tft.drawFastVLine(x, y - 5, 11, C_TEXT);
    if (sun) { double se = sunSinElev(la, lo, slat, slon); lit = se > 0.105 ? 0 : (se > -0.105 ? 1 : 2); }
  }

  // solar numbers: right of the map, or under it in portrait
  int cx = L.portrait ? 6 : m.x + m.w + 8, cy = L.portrait ? m.y + m.h + 6 : top + 2;
  int colW = L.portrait ? (L.W - 12) / 2 : L.W - cx - 4;
  char t[40];
  auto item = [&](int i, const char* label, const char* val, uint16_t col) {
    int x = L.portrait ? cx + (i % 2) * colW : cx;
    int y = L.portrait ? cy + (i / 2) * 16 : cy + i * 16;
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(C_DIM, C_BG);
    tft.drawString(label, x, y + 4, 1);
    tft.setTextColor(col, C_BG);
    tft.drawString(val, x + (colW >= 110 ? 52 : 44), y, 2);
  };
  const char* here[3] = {"daylight", "grayline", "dark"};
  uint16_t hereCol[3] = {C_TEXT, C_AMBER, C_DIM};
  int n = 0;
  if (have) {
    snprintf(t, sizeof t, "%d", sd.sfi); item(n++, "SFI", t, C_TEXT);
    snprintf(t, sizeof t, "%d", sd.ssn); item(n++, "Spots", t, C_TEXT);
    snprintf(t, sizeof t, "%d", sd.a); item(n++, "A", t, sd.a >= 30 ? C_RED : (sd.a >= 16 ? C_AMBER : C_TEXT));
    snprintf(t, sizeof t, "%d", sd.k); item(n++, "K", t, sd.k >= 5 ? C_RED : (sd.k >= 3 ? C_AMBER : C_GREEN));
    item(n++, "X-ray", sd.xray[0] ? sd.xray : "--", sd.xray[0] == 'X' ? C_RED : (sd.xray[0] == 'M' ? C_AMBER : C_TEXT));
    item(n++, "Noise", sd.noise[0] ? sd.noise : "--", C_TEXT);
  }
  int rows = L.portrait ? (n + 1) / 2 : n;

  // band ratings
  int ty = L.portrait ? cy + rows * 16 + 6 : m.y + m.h + 6;
  int rowH = 15;
  if (ty + 5 * rowH > L.H - 12) rowH = max(11, (L.H - 12 - ty) / 5);
  int c0 = 6, c1 = L.W * 2 / 5, c2 = L.W * 7 / 10;
  bool dayNow = lit == 0 || lit == 1;
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(lit >= 0 ? hereCol[lit] : C_DIM, C_BG);   // the band column's heading says if it's day here
  tft.drawString(lit >= 0 ? (String(here[lit]) + " here").c_str() : "Band", c0, ty, 1);
  tft.setTextColor(lit >= 0 && dayNow ? C_ACCENT : C_DIM, C_BG);
  tft.drawString("Day", c1, ty, 1);
  tft.setTextColor(lit >= 0 && !dayNow ? C_ACCENT : C_DIM, C_BG);
  tft.drawString("Night", c2, ty, 1);
  static const char* RATE[4] = {"--", "Poor", "Fair", "Good"};
  for (int i = 0; i < 4; i++) {
    int y = ty + (i + 1) * rowH - 2;
    tft.setTextColor(C_TEXT, C_BG);
    tft.drawString(SOLAR_BANDS[i], c0, y, 2);
    for (int k = 0; k < 2; k++) {
      int r = have ? sd.band[i][k] : 0;
      uint16_t col = r == 3 ? C_GREEN : (r == 2 ? C_AMBER : (r == 1 ? C_RED : C_DIM));
      tft.setTextColor(col, C_BG);
      tft.drawString(RATE[r], k ? c2 : c1, y, 2);
    }
  }
  // footer: source, age or what went wrong
  tft.setTextDatum(BC_DATUM);
  tft.setTextColor(st[0] ? C_AMBER : C_DIM, C_BG);
  String foot = st[0] ? String(st) : (have ? String("hamqsl.com  ") + sd.updated
                                           : String(S.solar ? "fetching from hamqsl.com..." : "Solar data is off in SETUP"));
  tft.drawString(fitText(foot, L.W - 8, 1), L.W / 2, L.H - 2, 1);
}

void showCond() {
  screen = SCR_COND;
  panelCtl = -1;
  SolarData sd;
  if (S.solar && !solarSnap(sd)) solarWant = true;
  drawCond();
}

void onCondPress(int x, int y) {
  if (y >= TITLE_H) return;
  if (x < 72) showMain();
  else if (x > L.W - 72) {
    if (!S.solar) return;
    solarWant = true;
    setSolarStatus("refreshing...");
    drawCond();
  }
}

// ============================================================================
// Radio audio and push to talk over jeSDR's web interface (boards with a codec)
// ============================================================================
#include "web_audio.h"

// PTT pressed on the screen: jeSDR only takes a microphone in the voice modes, and the band
// guard applies as for macros
void pttDown() {
  if (!webAudioUp()) { guardNotice("PTT: radio audio isn't connected"); return; }
  const char* m = curMode();
  static const char* NOT_VOICE[] = {"CW", "CWR", "FT8", "FT4", "FT2", "JTTY", "RTTY", "PSK31"};
  for (const char* v : NOT_VOICE)
    if (!strcasecmp(m, v)) { guardNotice("PTT: voice modes only"); return; }
  char why[48];
  if (!txAllowed(why, sizeof why)) { guardNotice(why); return; }
  webAudioPtt(true);
}

void pttUp() { webAudioPtt(false); }

// ============================================================================
// Tuning knob: a rotary encoder (KY-040 or similar) on spare GPIOs
// ============================================================================
// Turn: tune by the current step (faster spins take bigger strides), or adjust the control
// whose panel is open. Press: next tuning step (10 Hz, 100 Hz, 1 kHz, 10 kHz). Hold: LOCK.
const uint8_t KNOB_DIV[] = {4, 2, 1};       // encoder steps per click: full, half, quarter-step encoders
volatile int32_t knobRaw = 0;
volatile uint8_t knobAB = 0;
int8_t knobPinA = -1, knobPinB = -1, knobPinSw = -1;
bool knobOn = false;
char knobMsg[64] = "";

void IRAM_ATTR knobIsr() {
  static const int8_t T[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
  uint8_t ab = (uint8_t)((digitalRead(knobPinA) << 1) | digitalRead(knobPinB));
  knobAB = (uint8_t)(((knobAB << 2) | ab) & 0x0F);
  knobRaw += T[knobAB];
}

// Is this GPIO free for the knob on this board? Display, touch, flash and serial pins aren't.
// Status LED pins may be taken: the LED then stops using them.
bool knobPinFree(int p, char* why, int cap) {
  if (p < 0) { snprintf(why, cap, "pin not set"); return false; }
  static const int8_t USED[] = {
#if HAL_KIND == HAL_SPI
    LCD_SCLK, LCD_MOSI, LCD_MISO, LCD_CS, LCD_DC, LCD_RST, LCD_BL,
#endif
#if defined(TOUCH_XPT_SEP)
    25, 32, 39, 33, 36,
#endif
#if defined(TOUCH_CS)
    TOUCH_CS,
#endif
#if defined(TP_SDA)
    TP_SDA, TP_SCL, TP_RST, TP_INT,
#endif
#if defined(CONFIG_IDF_TARGET_ESP32)
    1, 3, 6, 7, 8, 9, 10, 11,                     // serial, flash
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
    19, 20, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37,   // USB, flash and PSRAM
#endif
  };
  for (int8_t u : USED) if (u >= 0 && u == p) { snprintf(why, cap, "GPIO %d is used by the display or touch", p); return false; }
#if defined(CONFIG_IDF_TARGET_ESP32)
  if (p > 39 || p == 20 || p == 24 || (p >= 28 && p <= 31)) { snprintf(why, cap, "GPIO %d doesn't exist", p); return false; }
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  if (p > 48 || (p >= 22 && p <= 25)) { snprintf(why, cap, "GPIO %d doesn't exist", p); return false; }
#endif
  return true;
}

void knobEnd() {
  if (knobOn) {
    detachInterrupt(knobPinA);
    detachInterrupt(knobPinB);
  }
  knobOn = false;
  halLedBlocked = 0;
}

void knobBegin() {
  knobEnd();
  knobMsg[0] = 0;
  if (!S.knob) return;
  char why[48];
  int pins[3] = {S.knA, S.knB, S.knSw};
  for (int i = 0; i < 3; i++) {
    if (i == 2 && pins[i] < 0) continue;          // the push button is optional
    if (!knobPinFree(pins[i], why, sizeof why)) { snprintf(knobMsg, sizeof knobMsg, "%s: %s", i == 0 ? "A" : (i == 1 ? "B" : "button"), why); return; }
    for (int j = 0; j < i; j++) if (pins[j] == pins[i]) { snprintf(knobMsg, sizeof knobMsg, "GPIO %d is set twice", pins[i]); return; }
  }
  knobPinA = S.knA; knobPinB = S.knB; knobPinSw = S.knSw;
#if defined(LED_RGB3)
  for (int p : pins) if (p == LED_R || p == LED_G || p == LED_B) halLedBlocked |= 1ULL << p;   // the knob wins
#endif
  // input-only pins (34-39 on the ESP32) have no pull-up: the encoder module must have its own
  pinMode(knobPinA, INPUT_PULLUP);
  pinMode(knobPinB, INPUT_PULLUP);
  if (knobPinSw >= 0) pinMode(knobPinSw, INPUT_PULLUP);
  knobAB = (uint8_t)((digitalRead(knobPinA) << 1) | digitalRead(knobPinB));
  knobRaw = 0;
  attachInterrupt(knobPinA, knobIsr, CHANGE);
  attachInterrupt(knobPinB, knobIsr, CHANGE);
  knobOn = true;
  snprintf(knobMsg, sizeof knobMsg, "on: A %d, B %d, button %d", knobPinA, knobPinB, knobPinSw);
}

String knobRowText() {
  if (S.knA < 0 || S.knB < 0) return "set pins on web page";
  if (!S.knob) return "Off";
  if (!knobOn) return "pin problem: see web page";
  return "On";
}

// tune by n steps of the current step, snapping to it first (like the TUNE buttons)
void knobTune(int n) {
  if (locked || !n || !rig.freq) return;
  int64_t f = rig.freq, st = tuneStep;
  int64_t base = (f / st) * st;
  if (f != base) { f = n > 0 ? base + st : base; n += n > 0 ? -1 : 1; }
  f += (int64_t)n * st;
  setFreq((uint32_t)constrain(f, (int64_t)100000, (int64_t)60000000));
}

void knobPoll() {
  if (!knobOn) return;
  int div = KNOB_DIV[S.knDiv];
  noInterrupts();
  int32_t raw = knobRaw;
  int32_t clicks = raw / div;
  knobRaw = raw - clicks * div;
  interrupts();
  if (S.knRev) clicks = -clicks;
  if (clicks) {
    lastActivity = millis();
    if (dimmed) { wakeScreen(); clicks = 0; }       // the first turn only wakes the screen
  }
  if (clicks && screen == SCR_MAIN) {
    static uint32_t lastAt = 0;
    uint32_t now = millis();
    if (now - lastAt < 40 && abs(clicks) >= 2) clicks *= 4;   // a fast spin covers more ground
    lastAt = now;
    if (panelCtl >= 0) {                            // the open control's panel
      for (int i = 0; i < abs(clicks) && i < 20; i++) ctlStep(panelCtl, clicks > 0 ? 1 : -1);
      panelTouched = millis();
    } else knobTune(clicks);
  }
  // push button: debounced; short press = next step, hold = LOCK
  if (knobPinSw < 0) return;
  static bool down = false, held = false;
  static uint32_t changedAt = 0, downAt = 0;
  bool now = digitalRead(knobPinSw) == LOW;
  uint32_t t = millis();
  if (now != down && t - changedAt > 30) {
    changedAt = t;
    down = now;
    if (down) { downAt = t; held = false; lastActivity = t; }
    else if (!held && screen == SCR_MAIN) {
      if (dimmed) { wakeScreen(); return; }
      static const uint32_t STEPS[] = {10, 100, 1000, 10000};
      int i = 0;
      while (i < 4 && STEPS[i] != tuneStep) i++;
      tuneStep = STEPS[(i + 1) % 4];
      dHeader = dSub = dTiles = true;
    }
  }
  if (down && !held && t - downAt > 700) {
    held = true;
    wakeScreen();
    if (screen == SCR_MAIN) { locked = !locked; dHeader = dSub = dTiles = true; }
  }
}

// ============================================================================
// Touch
// ============================================================================
bool readTouch(int& x, int& y) {
  int rx, ry;
  if (!halTouchRaw(rx, ry)) return false;
#if TOUCH_DEBUG
  Serial.printf("raw x=%d y=%d\n", rx, ry);
#endif
  // raw -> landscape (rotation 1) coordinates first
  int lx, ly;
  if (S.calValid) {                                 // on-screen calibration
    lx = (int)lroundf(S.cal[0] * rx + S.cal[1] * ry + S.cal[2]);
    ly = (int)lroundf(S.cal[3] * rx + S.cal[4] * ry + S.cal[5]);
  } else {                                          // board defaults (display_hal.h)
    halTouchGuess(rx, ry, lx, ly);
  }
  lx = constrain(lx, 0, HAL_LW - 1);
  ly = constrain(ly, 0, HAL_LH - 1);
  // then turned to match the display rotation
  switch (S.rot) {
    case 0:  x = HAL_LH - 1 - ly; y = lx;              break;
    case 2:  x = ly;              y = HAL_LW - 1 - lx; break;
    case 3:  x = HAL_LW - 1 - lx; y = HAL_LH - 1 - ly; break;
    default: x = lx;              y = ly;              break;
  }
  return true;
}

Target hitPanel(int x, int y) {
  if (inRect(x, y, panelClose())) return T_P_CLOSE;
  Rect b = panelBar();
  Rect bb = {b.x, (int16_t)(b.y - 6), b.w, (int16_t)(b.h + 12)};
  if (inRect(x, y, bb)) return T_P_BAR;
  for (int i = 0; i < panelBtnCount(panelCtl); i++)
    if (inRect(x, y, panelBtn(panelCtl, i))) return (Target)(T_P_DN + i);
  return T_P_NONE;
}

Target hitMain(int x, int y) {
  if (L.ptt.w && inRect(x, y, L.ptt)) return T_PTT;
  if (L.clock.w ? inRect(x, y, L.clock) : (y >= L.subY && y < L.subY + L.subH && x >= L.W - 92)) return T_CLOCK;
  if (inRect(x, y, L.band)) return T_BAND;
  if (inRect(x, y, L.mode)) return T_MODE;
  if (inRect(x, y, L.freq)) return T_FREQ;
  if (y >= L.scoY && y < L.scoY + L.scoH) return panelCtl >= 0 ? hitPanel(x, y) : T_SCOPE;
  int i = constrain((x - 2) / (L.tileW + 2), 0, 4);
  if (y >= L.ctlY && y < L.ctlY + L.ctlH) { hitIdx = i; return i < 4 ? T_CTL : T_PAGE; }
  if (y >= L.tileY) {
    const Target t[] = {T_TUNE_DN, T_FREQKEY, T_TUNE_UP, T_LOCK, T_SETUP};
    return t[i];
  }
  return T_NONE;
}

void tune(int dir) {
  if (locked) return;
  int64_t f = rig.freq;
  int64_t base = (f / tuneStep) * tuneStep;
  if (f != base) f = dir > 0 ? base + tuneStep : base;
  else f += (int64_t)dir * tuneStep;
  setFreq((uint32_t)f);
}







void onPanelPress(Target t, int x) {
  if (panelCtl < 0) return;
  panelTouched = millis();
  Ctl& c = CTL[panelCtl];
  switch (t) {
    case T_P_CLOSE: closePanel(); return;
    case T_P_BAR: { Rect b = panelBar(); ctlSetFraction(panelCtl, (float)(x - b.x) / b.w); break; }
    case T_P_DN: ctlStep(panelCtl, -1); break;
    case T_P_UP: ctlStep(panelCtl, +1); break;
    case T_P_TOGGLE: c.on = !c.on; c.known = true; ctlSendOffset(panelCtl); dCtl = dSub = true; break;
    case T_P_CLR: c.offset = 0; c.known = true; ctlSendOffset(panelCtl); dCtl = dSub = true; break;
    default: break;
  }
  dPanel = true;
}

void onMainPress(Target t, int x, int y) {
  switch (t) {
    case T_CLOCK: showCond(); break;
    case T_PTT:   pttDown(); break;
    case T_BAND: if (!locked) showBandSheet(); break;
    case T_MODE: if (!locked) showModeSheet(); break;
    case T_FREQ: {
      int rx = x - L.freq.x;
      for (int i = 0; i < nDigits; i++)
        if (rx >= digits[i].x0 - 2 && rx <= digits[i].x1 + 2) {
          tuneStep = digits[i].place;
          dHeader = dTiles = dSub = true;               // the STEP badge too
          break;
        }
      break;
    }
    case T_SCOPE:
      if (wfMode() && !locked) {                    // tap to tune
        if (y - L.scoY < L.specH && spotTap(x, y - L.scoY)) break;   // on a spot: its exact frequency
        if (cwOn && y - L.scoY >= L.scoH - CW_STRIP_H) { zeroBeat(); break; }   // CW text strip: zero-beat
        float off = (x - L.W / 2) * (float)SPANS[S.spanIdx] / L.W;
        uint32_t f = (uint32_t)((int64_t)rig.freq + (int64_t)off);
        setFreq((f + 5) / 10 * 10);
      }
      break;
    case T_CTL:     ctlTap(curPages()[pageIdx].ids[hitIdx]); break;
    case T_PAGE:    closePanel(); pageIdx = (pageIdx + 1) % NPAGES; dCtl = true; break;
    case T_TUNE_DN: tune(-1); break;
    case T_TUNE_UP: tune(+1); break;
    case T_FREQKEY: if (!locked) showFreqEntry(); break;
    case T_LOCK:    locked = !locked; dHeader = dSub = dTiles = true; break;
    case T_SETUP:   panelCtl = -1; showSetup(); break;
    case T_P_DN: case T_P_UP: case T_P_TOGGLE: case T_P_CLR: case T_P_BAR: case T_P_CLOSE:
      onPanelPress(t, x);
      break;
    default: break;
  }
  (void)y;
}

void onSetupPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) {                                   // Done
      saveSettings();
      if (netDirty) { startNetwork(); netDirty = false; }
      setupPage = 0;
      showMain();
    } else if (x > L.W - 72) {                      // More / Back
      setupPage = (setupPage + 1) % SETUP_PAGES;
      showSetup();
    }
    return;
  }
  int pos = setupFirst() + (y - TITLE_H) / setupRowH();
  if (pos >= setupLast()) return;
  int r = SETUP_ORDER[pos];
  switch (r) {
    case R_SSID: showWifi(); break;
    case R_PASS: showKeyboard(KT_PASS, "Wi-Fi password for " + S.ssid, S.pass); break;
    case R_HOST: showKeyboard(KT_HOST, "IP address of the radio running jeSDR", S.host); break;
    case R_ROT: {
      int k = 0;
      while (k < 4 && ROT_ORDER[k] != S.rot) k++;
      S.rot = ROT_ORDER[(k + 1) % 4];
      saveSettings();
      applyRotation();
      showSetup();
      break;
    }
    case R_CAL: startCalibration(); break;
    case R_INV:
    case R_SWAP:
      if (r == R_INV) S.invert = !S.invert;
      else S.swapRB = !S.swapRB;
      halSetPanelOpts(S.invert, S.swapRB);
      saveSettings();
      showSetup();
      break;
    case R_WF:    S.wf = !S.wf; updateIqWanted(); dScope = true; drawSetupRow(R_WF); break;
    case R_SPAN:  S.spanIdx = (S.spanIdx + 1) % NSPANS; wfStatsInit = false; drawSetupRow(R_SPAN); break;
    case R_IQINV: S.inv = !S.inv; drawSetupRow(R_IQINV); break;
    case R_PEAK:  S.peakIdx = (S.peakIdx + 1) % 5; drawSetupRow(R_PEAK); break;
    case R_WFBLK: S.wfBlk = (S.wfBlk + 1) % 6; drawSetupRow(R_WFBLK); break;
    case R_WFCON: S.wfCon = (S.wfCon + 1) % 4; drawSetupRow(R_WFCON); break;
    case R_BPLAN: S.bandPlan = (S.bandPlan + 1) % 5; drawSetupRow(R_BPLAN); break;
    case R_UNITS: S.miles = !S.miles; drawSetupRow(R_UNITS); break;
    case R_POTA:  S.pota = !S.pota; spotRestart = true; drawSetupRow(R_POTA); break;
    case R_SWRMAX: S.swrMax = (S.swrMax + 1) % 4; drawSetupRow(R_SWRMAX); break;
    case R_BGUARD: S.bandGuard = !S.bandGuard; drawSetupRow(R_BGUARD); break;
    case R_BRIGHT:
      S.bright = (S.bright + 1) % 4;
      halSetBrightness(brightLevel());
      drawSetupRow(R_BRIGHT);
      break;
    case R_DIM: S.dim = (S.dim + 1) % 6; wakeScreen(); drawSetupRow(R_DIM); break;
    case R_NIGHT:
      S.night = !S.night;
      applyTheme(S.night);
      saveSettings();
      showSetup();
      break;
    case R_KNOB:
      if (S.knA < 0 || S.knB < 0) break;           // pins first, on the web page
      S.knob = !S.knob;
      knobBegin();
      drawSetupRow(R_KNOB);
      break;
    case R_AUDIO:
      S.audio = !S.audio;
      if (S.audio) webAudioBegin();
      saveSettings();
      applyRotation();                              // the PTT button comes or goes
      showSetup();
      break;
    case R_VOL: S.vol = S.vol >= 10 ? 0 : S.vol + 1; drawSetupRow(R_VOL); break;
    case R_SOLAR: S.solar = !S.solar; if (S.solar) solarWant = true; dSub = true; drawSetupRow(R_SOLAR); break;
    case R_FW:
      if (!otaSupported() || otaState == OTA_CHECKING || otaState == OTA_RUNNING) break;
      if (otaState == OTA_AVAIL) {
        if (otaArmedAt && millis() - otaArmedAt < 5000) { otaArmedAt = 0; otaInstallReq = true; }
        else otaArmedAt = millis();
      } else if (WiFi.status() == WL_CONNECTED) otaCheckReq = true;
      drawSetupRow(R_FW);
      break;
    case R_CLUSTER:
      S.cluster = (S.cluster + 1) % 5;
      if (S.cluster == 4 && !S.clusterHost.length()) S.cluster = 0;    // Custom needs a host (web page)
      spotRestart = true;
      drawSetupRow(R_CLUSTER);
      break;
    case R_RESET:
      if (resetArmedAt && millis() - resetArmedAt < 4000) resetAllSettings();
      resetArmedAt = millis();
      drawSetupRow(R_RESET);
      break;
  }
}

void onWifiPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) showSetup();
    else if (x > L.W - 72) scanWifi();
    return;
  }
  int i = (y - TITLE_H) / wifiRowH();
  int shown = min(netCount, wifiRows() - 1);
  if (i < shown) {
    if (netOpen[i]) {
      S.ssid = netSsid[i];
      S.pass = "";
      saveSettings();
      startNetwork();
      showSetup();
    } else {
      pendingSsid = netSsid[i];
      showKeyboard(KT_PASS, "Password for " + pendingSsid, pendingSsid == S.ssid ? S.pass : String(""));
    }
  } else if (i == shown) {
    showKeyboard(KT_SSID, "Network name (SSID)", "");
  }
}

void onKeyPress(int x, int y) {
  if (y < KB_TOP) return;
  int rh = kbRowH(), kw = kbKeyW();
  int r = (y - KB_TOP) / rh;
  if (r < 4) {
    int c = min(x / kw, 9);
    if (kbText.length() < 63) kbText += KB_ROWS[kbLayer][r][c];
    drawKbField();
    return;
  }
  int xx = 0;
  for (int k = 0; k < 6; k++) {
    int w = (k == 5) ? L.W - xx : (int)(KB_SPECIAL_U[k] * kw);
    if (x >= xx && x < xx + w) {
      switch (k) {
        case 0: kbLayer = kbLayer == 1 ? 0 : 1; drawKeyboard(); break;
        case 1: kbLayer = kbLayer == 2 ? 0 : 2; drawKeyboard(); break;
        case 2: if (kbText.length() < 63) kbText += ' '; drawKbField(); break;
        case 3: if (kbText.length()) kbText.remove(kbText.length() - 1); drawKbField(); break;
        case 4: keyboardDone(false); break;
        case 5: keyboardDone(true); break;
      }
      return;
    }
    xx += w;
  }
}

void handleTouch() {
  static bool active = false;
  static Target tgt = T_NONE;
  static uint32_t pressedAt = 0, lastRepeat = 0, lastSeen = 0;
  int x, y;
  bool down = readTouch(x, y);
  uint32_t now = millis();

  if (down) {
    lastSeen = now;
    lastActivity = now;
    static int touchLogs = 0;                        // the first presses go to the serial log
    if (!active && touchLogs < 12) { touchLogs++; Serial.printf("[touch] press at %d,%d (screen %d)\n", x, y, (int)screen); }
    if (!active && dimmed) {                         // the first touch only wakes the screen
      wakeScreen();
      active = true;
      tgt = T_NONE;
      return;
    }
    if (!active) {
      active = true;
      pressedAt = lastRepeat = now;
      tgt = T_NONE;
      switch (screen) {
        case SCR_MAIN:  tgt = hitMain(x, y); onMainPress(tgt, x, y); break;
        case SCR_SETUP: onSetupPress(x, y); break;
        case SCR_WIFI:  onWifiPress(x, y); break;
        case SCR_KEYS:  onKeyPress(x, y); break;
        case SCR_BAND: case SCR_MODE: onSheetPress(x, y); break;
        case SCR_FREQ:  onFreqPress(x, y); break;
        case SCR_CAL:   onCalPress(x, y); break;
        case SCR_DECODES: onDecodesPress(x, y); break;
        case SCR_MACROS:  onMacrosPress(x, y); break;
        case SCR_HEARD:   onHeardPress(x, y); break;
        case SCR_MEM:     onMemPress(x, y); break;
        case SCR_SPOTS:   onSpotListPress(x, y); break;
        case SCR_COND:    onCondPress(x, y); break;
      }
    } else if (screen == SCR_CAL && calStep >= 4 && y > TITLE_H) {
      tft.fillCircle(x, y, 2, C_ACCENT);              // touch test: draw while dragging
    } else if (screen == SCR_MAIN) {
      bool rep = now - pressedAt > 450 && now - lastRepeat > 90;
      if (rep && (tgt == T_TUNE_DN || tgt == T_TUNE_UP)) {            // hold to keep tuning
        lastRepeat = now;
        tune(tgt == T_TUNE_DN ? -1 : +1);
      } else if (rep && (tgt == T_P_DN || tgt == T_P_UP)) {           // hold - / +
        lastRepeat = now;
        onPanelPress(tgt, x);
      } else if (tgt == T_P_BAR && now - lastRepeat > 80) {           // drag along the bar
        lastRepeat = now;
        onPanelPress(T_P_BAR, x);
      }
    }
  } else if (active && now - lastSeen > 60) {        // debounce the resistive panel
    if (tgt == T_PTT) pttUp();                        // letting go of PTT un-keys
    active = false;
    tgt = T_NONE;
  }
}

// ============================================================================
// Setup / loop
// ============================================================================
// ============================================================================
// Screenshots
//
// Pixels are read back from the display controller (readRectRGB), so a
// screenshot shows exactly what is on the glass, in any rotation.
//
// USB: the PC sends "SCR\n" over the serial port. The reply is
//   "JSCR", width (u16 LE), height (u16 LE), format (u8, 1 = RLE565),
//   then per row: byte count (u16 LE) + runs of [count u8, RGB565 color u16 LE],
//   then "DONE". tools/jesdr_screen.py turns that into PNG files or a live window.
//
// Wi-Fi: http://<display-ip>/ shows the live screen with a "Save PNG" button;
//        http://<display-ip>/screen.bmp is the raw image.
// ============================================================================
static uint8_t shotRgb[HAL_MAXW * 3];
static uint8_t shotOut[HAL_MAXW * 3 + 2];

void sendScreenSerial() {
  const int W = L.W, H = L.H;
  Serial.write((const uint8_t*)"JSCR", 4);
  uint8_t hdr[5] = {(uint8_t)(W & 255), (uint8_t)(W >> 8), (uint8_t)(H & 255), (uint8_t)(H >> 8), 1};
  Serial.write(hdr, 5);
  for (int y = 0; y < H; y++) {
    tft.readRectRGB(0, y, W, 1, shotRgb);
    int o = 2, x = 0;
    while (x < W) {
      const uint8_t* p = shotRgb + x * 3;
      uint16_t c = ((p[0] & 0xF8) << 8) | ((p[1] & 0xFC) << 3) | (p[2] >> 3);
      int run = 1;
      while (x + run < W && run < 255) {
        const uint8_t* q = shotRgb + (x + run) * 3;
        if ((((q[0] & 0xF8) << 8) | ((q[1] & 0xFC) << 3) | (q[2] >> 3)) != c) break;
        run++;
      }
      shotOut[o++] = (uint8_t)run;
      shotOut[o++] = c & 255;
      shotOut[o++] = c >> 8;
      x += run;
    }
    shotOut[0] = (o - 2) & 255;
    shotOut[1] = (o - 2) >> 8;
    Serial.write(shotOut, o);
  }
  Serial.write((const uint8_t*)"DONE", 4);
}

void pollSerialCmd() {
  static char buf[16];
  static int n = 0;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      buf[n] = 0;
      if (!strcmp(buf, "SCR")) sendScreenSerial();
      n = 0;
    } else if (n < (int)sizeof(buf) - 1) {
      buf[n++] = c;
    }
  }
}


// the page itself lives in shot_page.h (kept out of the .ino so the IDE's
// prototype scanner doesn't mistake its JavaScript for C++ functions)

// ----- web settings: everything on the SETUP screen -----
uint32_t webNetRestartAt = 0;      // deferred so the HTTP reply goes out first
uint32_t webResetAt = 0;
bool webRoutes = false;

bool webAuth() {
  if (!strlen(WEB_PASSWORD)) return true;
  if (web.authenticate("admin", WEB_PASSWORD)) return true;
  web.requestAuthentication();
  return false;
}

String jsonEsc(const String& v) {
  String o;
  for (unsigned i = 0; i < v.length(); i++) {
    char c = v.charAt(i);
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c >= 0x20) o += c;
  }
  return o;
}

void redrawCurrentScreen() {
  switch (screen) {
    case SCR_SETUP:   showSetup(); break;
    case SCR_DECODES: showDecodes(); break;
    case SCR_MACROS:  showMacros(); break;
    case SCR_HEARD:   showHeard(); break;
    case SCR_MEM:     showMem(); break;
    case SCR_SPOTS:   showSpotList(); break;
    case SCR_COND:    showCond(); break;
    default:          showMain(); break;
  }
}

void handleGetSettings() {
  if (!webAuth()) return;
  String j = "{\"ssid\":\"";
  j += jsonEsc(S.ssid);
  j += "\",\"pass_set\":";
  j += S.pass.length() ? "true" : "false";
  j += ",\"host\":\"";
  j += jsonEsc(S.host);
  j += "\",\"rot\":";
  j += String(S.rot);
  j += ",\"invert\":";
  j += S.invert ? "true" : "false";
  j += ",\"swaprb\":";
  j += S.swapRB ? "true" : "false";
  j += ",\"panelopts\":";
  j += HAL_PANEL_OPTS ? "true" : "false";
  j += ",\"cal\":";
  j += S.calValid ? "true" : "false";
  j += ",\"wf\":";
  j += S.wf ? "true" : "false";
  j += ",\"span\":";
  j += String(SPANS[S.spanIdx]);
  j += ",\"iqinv\":";
  j += S.inv ? "true" : "false";
  j += ",\"peak\":" + String(S.peakIdx);
  j += ",\"wfblk\":" + String(S.wfBlk);
  j += ",\"wfcon\":" + String(S.wfCon);
  j += ",\"bplan\":" + String(S.bandPlan);
  j += ",\"miles\":";
  j += S.miles ? "true" : "false";
  j += ",\"pota\":";
  j += S.pota ? "true" : "false";
  j += ",\"cluster\":" + String(S.cluster);
  j += ",\"chost\":\"" + jsonEsc(S.clusterHost) + "\"";
  j += ",\"spotstatus\":\"" + jsonEsc(String(spotStatus)) + "\"";
  j += ",\"swrmax\":" + String(S.swrMax);
  j += ",\"bguard\":";
  j += S.bandGuard ? "true" : "false";
  j += ",\"bright\":" + String(S.bright) + ",\"dim\":" + String(S.dim);
  j += ",\"night\":";
  j += S.night ? "true" : "false";
  j += ",\"solar\":";
  j += S.solar ? "true" : "false";
  j += ",\"knob\":";
  j += S.knob ? "true" : "false";
  j += ",\"kna\":" + String(S.knA) + ",\"knb\":" + String(S.knB) + ",\"kns\":" + String(S.knSw);
  j += ",\"supply\":";
  if (supplyOk) { char sb[48]; snprintf(sb, sizeof sb, "{\"v\":%.2f,\"a\":%.2f}", (float)supplyV, (float)supplyA); j += sb; }
  else j += "null";
  j += ",\"hasaudio\":";
#if defined(HAL_AUDIO_TAB5)
  j += "true";
#else
  j += "false";
#endif
  j += ",\"audio\":";
  j += S.audio ? "true" : "false";
  j += ",\"vol\":" + String(S.vol) + ",\"wpassset\":";
  j += S.webPass.length() ? "true" : "false";
  j += ",\"audiost\":\"" + jsonEsc(String(webAudioStatus())) + "\"";
  j += ",\"kndiv\":" + String(S.knDiv) + ",\"knrev\":";
  j += S.knRev ? "true" : "false";
  j += ",\"knmsg\":\"" + jsonEsc(String(knobMsg)) + "\"";
  j += ",\"ota\":{\"supported\":";
  j += otaSupported() ? "true" : "false";
  j += ",\"state\":" + String(otaState) + ",\"remote\":\"" + jsonEsc(String(otaRemote)) + "\",\"msg\":\"" +
       jsonEsc(String(otaMsg)) + "\"}";
  j += ",\"ftm\":[";
  for (int i = 0; i < 4; i++) {
    if (i) j += ",";
    j += "\"";
    j += jsonEsc(S.ftm[i]);
    j += "\"";
  }
  j += "]";
  j += ",\"ip\":\"";
  j += WiFi.localIP().toString();
  j += "\",\"version\":\"";
  j += FW_VERSION;
  j += "\",\"board\":\"";
  j += BOARD_NAME;
  j += "\"}";
  web.sendHeader("Cache-Control", "no-store");
  web.send(200, "application/json", j);
}

void handlePostSettings() {
  if (!webAuth()) return;
  bool net = false, rot = false;
  if (web.hasArg("ssid")) {
    String v = web.arg("ssid");
    v.trim();
    if (v.length() && v != S.ssid) { S.ssid = v; net = true; }
  }
  if (web.arg("open") == "1") {
    if (S.pass.length()) { S.pass = ""; net = true; }
  } else if (web.hasArg("pass") && web.arg("pass").length() && web.arg("pass") != S.pass) {
    S.pass = web.arg("pass");
    net = true;
  }
  if (web.hasArg("host")) {
    String v = web.arg("host");
    v.trim();
    if (v.length() && v != S.host) { S.host = v; net = true; }
  }
  if (web.hasArg("rot")) {
    int r = web.arg("rot").toInt();
    if (r >= 0 && r <= 3 && r != S.rot) { S.rot = r; rot = true; }
  }
  if (web.hasArg("invert")) {
    bool v = web.arg("invert") == "1";
    if (v != S.invert) { S.invert = v; halSetPanelOpts(S.invert, S.swapRB); }
  }
  if (web.hasArg("swaprb")) {
    bool v = web.arg("swaprb") == "1";
    if (v != S.swapRB) { S.swapRB = v; halSetPanelOpts(S.invert, S.swapRB); }
  }
  if (web.hasArg("wf")) {
    bool v = web.arg("wf") == "1";
    if (v != S.wf) { S.wf = v; updateIqWanted(); dScope = true; }
  }
  if (web.hasArg("span")) {
    long v = web.arg("span").toInt();
    for (int k = 0; k < NSPANS; k++) if ((long)SPANS[k] == v && k != S.spanIdx) { S.spanIdx = k; wfStatsInit = false; }
  }
  if (web.hasArg("iqinv")) S.inv = web.arg("iqinv") == "1";
  if (web.hasArg("peak"))  S.peakIdx  = constrain((int)web.arg("peak").toInt(), 0, 4);
  if (web.hasArg("wfblk")) S.wfBlk    = constrain((int)web.arg("wfblk").toInt(), 0, 5);
  if (web.hasArg("wfcon")) S.wfCon    = constrain((int)web.arg("wfcon").toInt(), 0, 3);
  if (web.hasArg("bplan")) S.bandPlan = constrain((int)web.arg("bplan").toInt(), 0, 4);
  if (web.hasArg("miles")) S.miles    = web.arg("miles") == "1";
  if (web.hasArg("swrmax")) S.swrMax  = constrain((int)web.arg("swrmax").toInt(), 0, 3);
  if (web.hasArg("bguard")) S.bandGuard = web.arg("bguard") == "1";
  if (web.hasArg("bright")) { S.bright = constrain((int)web.arg("bright").toInt(), 0, 3); halSetBrightness(brightLevel()); }
  if (web.hasArg("dim"))    { S.dim = constrain((int)web.arg("dim").toInt(), 0, 5); wakeScreen(); }
  if (web.hasArg("night"))  { bool n = web.arg("night") == "1"; if (n != S.night) { S.night = n; themeDirty = true; } }
  if (web.hasArg("knob") || web.hasArg("kna")) {
    if (web.hasArg("knob"))  S.knob  = web.arg("knob") == "1";
    if (web.hasArg("kna"))   S.knA   = constrain((int)web.arg("kna").toInt(), -1, 63);
    if (web.hasArg("knb"))   S.knB   = constrain((int)web.arg("knb").toInt(), -1, 63);
    if (web.hasArg("kns"))   S.knSw  = constrain((int)web.arg("kns").toInt(), -1, 63);
    if (web.hasArg("kndiv")) S.knDiv = constrain((int)web.arg("kndiv").toInt(), 0, 2);
    if (web.hasArg("knrev")) S.knRev = web.arg("knrev") == "1";
    knobBegin();
  }
  if (web.hasArg("audio")) {
    bool a = web.arg("audio") == "1";
    if (web.hasArg("vol")) S.vol = constrain((int)web.arg("vol").toInt(), 0, 10);
    if (web.hasArg("wpass") && web.arg("wpass").length()) S.webPass = web.arg("wpass");
#if defined(HAL_AUDIO_TAB5)
    if (a != S.audio) { S.audio = a; if (a) webAudioBegin(); themeDirty = true; relayoutDirty = true; }
#endif
  }
  if (web.hasArg("solar"))  { bool o = web.arg("solar") == "1"; if (o && !S.solar) solarWant = true; S.solar = o; dSub = true; }
  if (web.hasArg("pota") || web.hasArg("cluster") || web.hasArg("chost")) {
    bool p = web.hasArg("pota") ? web.arg("pota") == "1" : S.pota;
    int c = web.hasArg("cluster") ? constrain((int)web.arg("cluster").toInt(), 0, 4) : S.cluster;
    String h = web.hasArg("chost") ? web.arg("chost") : S.clusterHost;
    h.trim();
    if (p != S.pota || c != S.cluster || h != S.clusterHost) { S.pota = p; S.cluster = c; S.clusterHost = h; spotRestart = true; }
  }
  for (int i = 0; i < 4; i++) {
    char k[6];
    snprintf(k, sizeof k, "ftm%d", i + 1);
    if (web.hasArg(k)) { String v = web.arg(k); v.trim(); S.ftm[i] = v; }
  }
  if (screen == SCR_MACROS) macroDirty = true;
  saveSettings();
  if (rot) { applyRotation(); redrawCurrentScreen(); }
  else if (screen == SCR_SETUP) showSetup();
  String j = "{\"ok\":true,\"reconnect\":";
  j += net ? "true" : "false";
  j += "}";
  web.send(200, "application/json", j);
  if (net) webNetRestartAt = millis() + 800;
}

void handleScan() {
  if (!webAuth()) return;
  int n = WiFi.scanNetworks();
  String j = "[";
  int shown = 0;
  for (int i = 0; i < n && shown < 20; i++) {
    String ss = WiFi.SSID(i);
    if (!ss.length()) continue;
    if (shown++) j += ",";
    j += "{\"ssid\":\"";
    j += jsonEsc(ss);
    j += "\",\"rssi\":";
    j += String(WiFi.RSSI(i));
    j += ",\"open\":";
    j += WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "true" : "false";
    j += "}";
  }
  j += "]";
  WiFi.scanDelete();
  web.send(200, "application/json", j);
}

void handleCalibrate() {
  if (!webAuth()) return;
  startCalibration();
  web.send(200, "application/json", "{\"ok\":true}");
}

// ---- Settings backup and restore ------------------------------------------------------------
// A text file with every key in the "jesdr" settings namespace, one per line:
//   jeSDR companion settings 1 <board env>
//   <type> <key> <value>       type: u8 i8 u16 i16 u32 i32 str blob; str is %-escaped, blob is hex
// Reading the namespace (not a fixed list) means new settings are backed up without changes here.
const char BACKUP_MAGIC[] = "jeSDR companion settings 1";

String pctEsc(const char* v) {
  String o;
  for (const char* p = v; *p; p++) {
    uint8_t c = *p;
    if (c < 0x21 || c == '%' || c > 0x7E) { char b[4]; snprintf(b, sizeof b, "%%%02X", c); o += b; }
    else o += (char)c;
  }
  return o;
}

void handleBackup() {
  if (!webAuth()) return;
  nvs_handle_t h;
  if (nvs_open("jesdr", NVS_READONLY, &h) != ESP_OK) { web.send(500, "text/plain", "No settings saved yet"); return; }
  web.sendHeader("Content-Disposition", String("attachment; filename=\"jesdr-companion-") + PIOENV + "-settings.txt\"");
  web.setContentLength(CONTENT_LENGTH_UNKNOWN);
  web.send(200, "text/plain", "");
  web.sendContent(String(BACKUP_MAGIC) + " " + (PIOENV[0] ? PIOENV : BOARD_NAME) + "\n");
  nvs_iterator_t it = nullptr;
  esp_err_t res = nvs_entry_find(NVS_DEFAULT_PART_NAME, "jesdr", NVS_TYPE_ANY, &it);
  while (res == ESP_OK) {
    nvs_entry_info_t e;
    nvs_entry_info(it, &e);
    String line;
    char b[24];
    switch (e.type) {
      case NVS_TYPE_U8:  { uint8_t v;  nvs_get_u8(h, e.key, &v);  snprintf(b, sizeof b, "u8 %s %u", e.key, v); line = b; break; }
      case NVS_TYPE_I8:  { int8_t v;   nvs_get_i8(h, e.key, &v);  snprintf(b, sizeof b, "i8 %s %d", e.key, v); line = b; break; }
      case NVS_TYPE_U16: { uint16_t v; nvs_get_u16(h, e.key, &v); line = String("u16 ") + e.key + " " + v; break; }
      case NVS_TYPE_I16: { int16_t v;  nvs_get_i16(h, e.key, &v); line = String("i16 ") + e.key + " " + v; break; }
      case NVS_TYPE_U32: { uint32_t v; nvs_get_u32(h, e.key, &v); line = String("u32 ") + e.key + " " + v; break; }
      case NVS_TYPE_I32: { int32_t v;  nvs_get_i32(h, e.key, &v); line = String("i32 ") + e.key + " " + v; break; }
      case NVS_TYPE_STR: {
        size_t n = 0;
        if (nvs_get_str(h, e.key, nullptr, &n) == ESP_OK && n < 1024) {
          char* v = (char*)malloc(n);
          if (v && nvs_get_str(h, e.key, v, &n) == ESP_OK) line = String("str ") + e.key + " " + pctEsc(v);
          free(v);
        }
        break;
      }
      case NVS_TYPE_BLOB: {
        size_t n = 0;
        if (nvs_get_blob(h, e.key, nullptr, &n) == ESP_OK && n <= 2048) {
          uint8_t* v = (uint8_t*)malloc(n ? n : 1);
          if (v && nvs_get_blob(h, e.key, v, &n) == ESP_OK) {
            line = String("blob ") + e.key + " ";
            line.reserve(line.length() + 2 * n);
            for (size_t i = 0; i < n; i++) { char x[3]; snprintf(x, sizeof x, "%02x", v[i]); line += x; }
          }
          free(v);
        }
        break;
      }
      default: break;
    }
    if (line.length()) web.sendContent(line + "\n");
    res = nvs_entry_next(&it);
  }
  nvs_release_iterator(it);
  nvs_close(h);
  web.sendContent("");
}

// Restore: check the whole file first, then replace every setting with the file's and restart.
// From a different board the touch calibration and the knob pins are left out.
void handleRestore() {
  if (!webAuth()) return;
  String body = web.arg("plain");
  int nl = body.indexOf('\n');
  String head = body.substring(0, nl < 0 ? body.length() : nl);
  head.trim();
  if (!head.startsWith(BACKUP_MAGIC)) { web.send(400, "text/plain", "That isn't a jeSDR companion settings file"); return; }
  String from = head.substring(strlen(BACKUP_MAGIC));
  from.trim();
  String here = PIOENV[0] ? PIOENV : BOARD_NAME;
  bool sameBoard = from == here;
  // pass 1 checks, pass 2 writes
  for (int pass = 0; pass < 2; pass++) {
    nvs_handle_t h = 0;
    if (pass == 1) {
      if (nvs_open("jesdr", NVS_READWRITE, &h) != ESP_OK) { web.send(500, "text/plain", "Can't open the settings"); return; }
      nvs_erase_all(h);
    }
    int pos = nl < 0 ? body.length() : nl + 1, lineNo = 1, count = 0;
    while (pos < (int)body.length()) {
      int e = body.indexOf('\n', pos);
      if (e < 0) e = body.length();
      String line = body.substring(pos, e);
      pos = e + 1;
      lineNo++;
      line.trim();
      if (!line.length()) continue;
      int s1 = line.indexOf(' '), s2 = s1 < 0 ? -1 : line.indexOf(' ', s1 + 1);
      String type = s1 < 0 ? line : line.substring(0, s1);
      String key = s1 < 0 ? String() : (s2 < 0 ? line.substring(s1 + 1) : line.substring(s1 + 1, s2));
      String val = s2 < 0 ? String() : line.substring(s2 + 1);
      bool ok = key.length() > 0 && key.length() < NVS_KEY_NAME_MAX_SIZE;
      if (ok && !sameBoard && (key == "cal" || key == "knA" || key == "knB" || key == "knS")) continue;
      long n = val.toInt();
      if (ok && type == "blob" && (val.length() % 2 || val.length() > 4096)) ok = false;
      if (ok && type != "u8" && type != "i8" && type != "u16" && type != "i16" && type != "u32" && type != "i32" &&
          type != "str" && type != "blob") ok = false;
      if (!ok) {
        if (h) nvs_close(h);
        web.send(400, "text/plain", "Line " + String(lineNo) + " isn't a setting: nothing was changed");
        return;
      }
      if (pass == 0) continue;
      const char* k = key.c_str();
      if (type == "u8") nvs_set_u8(h, k, (uint8_t)n);
      else if (type == "i8") nvs_set_i8(h, k, (int8_t)n);
      else if (type == "u16") nvs_set_u16(h, k, (uint16_t)n);
      else if (type == "i16") nvs_set_i16(h, k, (int16_t)n);
      else if (type == "u32") nvs_set_u32(h, k, (uint32_t)strtoul(val.c_str(), nullptr, 10));
      else if (type == "i32") nvs_set_i32(h, k, (int32_t)n);
      else if (type == "str") {
        String v;
        for (int i = 0; i < (int)val.length(); i++) {
          if (val[i] == '%' && i + 2 < (int)val.length()) { v += (char)strtol(val.substring(i + 1, i + 3).c_str(), nullptr, 16); i += 2; }
          else v += val[i];
        }
        nvs_set_str(h, k, v.c_str());
      } else {
        size_t len = val.length() / 2;
        uint8_t* b = (uint8_t*)malloc(len ? len : 1);
        if (b) {
          for (size_t i = 0; i < len; i++) b[i] = (uint8_t)strtol(val.substring(2 * i, 2 * i + 2).c_str(), nullptr, 16);
          nvs_set_blob(h, k, b, len);
          free(b);
        }
      }
      count++;
    }
    if (pass == 1) {
      nvs_commit(h);
      nvs_close(h);
      web.send(200, "text/plain", String("Restored ") + count + " settings" +
               (sameBoard ? "" : " (from a " + from + ": touch calibration and knob pins kept out)") + ". Restarting...");
      delay(800);
      ESP.restart();
    }
  }
}

void resetAllSettings() {
  prefs.begin("jesdr", false);
  prefs.clear();
  prefs.end();
  ESP.restart();
}

void handleOta() {
  String a = web.arg("action");
  if (!otaSupported()) { web.send(400, "text/plain", "This build updates over USB only"); return; }
  if (a == "check") { otaCheckReq = true; web.send(200, "text/plain", "checking"); return; }
  if (a == "install") {
    if (otaState != OTA_AVAIL) { web.send(409, "text/plain", "No update available; check first"); return; }
    otaInstallReq = true;
    web.send(200, "text/plain", "installing");
    return;
  }
  web.send(400, "text/plain", "action must be check or install");
}

void handleReset() {
  if (!webAuth()) return;
  if (web.arg("confirm") != "yes") { web.send(400, "application/json", "{\"ok\":false}"); return; }
  web.send(200, "application/json", "{\"ok\":true}");
  webResetAt = millis() + 500;
}

void handleShotPage() {
  if (!webAuth()) return;
  web.send_P(200, "text/html", SHOT_PAGE);
}

void handleShotBmp() {
  if (!webAuth()) return;
  const int W = L.W, H = L.H;
  const uint32_t rowBytes = W * 3;                     // 960 or 720: already a multiple of 4
  const uint32_t size = 54 + rowBytes * H;
  uint8_t h[54] = {0};
  h[0] = 'B'; h[1] = 'M';
  memcpy(h + 2, &size, 4);
  h[10] = 54; h[14] = 40;
  int32_t w32 = W, h32 = H;                            // positive height = bottom-up rows
  memcpy(h + 18, &w32, 4);
  memcpy(h + 22, &h32, 4);
  h[26] = 1; h[28] = 24;
  uint32_t img = rowBytes * H;
  memcpy(h + 34, &img, 4);
  web.sendHeader("Cache-Control", "no-store");
  web.setContentLength(size);
  web.send(200, "image/bmp", "");
  web.sendContent((const char*)h, 54);
  for (int y = H - 1; y >= 0; y--) {
    tft.readRectRGB(0, y, W, 1, shotRgb);
    for (int x = 0; x < W; x++) { uint8_t t = shotRgb[x * 3]; shotRgb[x * 3] = shotRgb[x * 3 + 2]; shotRgb[x * 3 + 2] = t; }  // RGB -> BGR
    web.sendContent((const char*)shotRgb, rowBytes);
  }
}

void pollWeb() {
  if (!SCREEN_WEB || DEMO_MODE) return;
  if (webResetAt && (int32_t)(millis() - webResetAt) >= 0) resetAllSettings();
  if (webNetRestartAt && (int32_t)(millis() - webNetRestartAt) >= 0) { webNetRestartAt = 0; startNetwork(); }
  if (WiFi.status() != WL_CONNECTED) return;
  if (!webRoutes) {
    web.on("/", handleShotPage);
    web.on("/screen.bmp", handleShotBmp);
    web.on("/api/settings", HTTP_GET, handleGetSettings);
    web.on("/api/settings", HTTP_POST, handlePostSettings);
    web.on("/api/scan", handleScan);
    web.on("/api/calibrate", HTTP_POST, handleCalibrate);
    web.on("/api/ota", HTTP_POST, handleOta);
    web.on("/api/reset", HTTP_POST, handleReset);
    web.on("/api/backup", HTTP_GET, handleBackup);
    web.on("/api/restore", HTTP_POST, handleRestore);
    webRoutes = true;
  }
  if (!webStarted) { web.begin(); webStarted = true; }
  web.handleClient();
}

void splash(const char* line) {
  tft.fillScreen(C_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_ACCENT, C_BG);
  tft.setFreeFont(&FreeSansBold18pt7b);
  tft.drawString("jeSDR", L.W / 2, L.H / 2 - 24);
  tft.setTextFont(1);
  tft.setTextColor(C_DIM, C_BG);
  tft.drawString("companion display", L.W / 2, L.H / 2 + 4, 2);
  tft.drawString(String(BOARD_NAME) + "  v" + FW_VERSION, L.W / 2, L.H / 2 + 20, 1);
  tft.setTextColor(C_TEXT, C_BG);
  tft.drawString(line, L.W / 2, L.H / 2 + 40, 2);
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  {
    static const char* RR[] = {"unknown", "power on", "external pin", "software restart", "crash (panic)",
                               "interrupt watchdog", "task watchdog", "other watchdog", "deep sleep",
                               "brownout (power supply dipped)", "SDIO"};
    int r = (int)esp_reset_reason();
    Serial.printf("\njeSDR companion v%s %s, last restart: %s\n", FW_VERSION, PIOENV,
                  r >= 0 && r < (int)(sizeof RR / sizeof RR[0]) ? RR[r] : "?");
  }
  halLedBegin();
  setLed(false, false, true);

  loadSettings();
  applyTheme(S.night);
  loadMems();
  maintTakeResult();
  uint32_t maint = otaLowMem() && (maintMagic == MAINT_CHECK || maintMagic == MAINT_INSTALL) ? maintMagic : 0;
  if (!maint) maintMagic = 0;

  halBegin();                                       // panel, backlight and touch (display_hal.h)
  halSetBrightness(brightLevel());
  if (!maint) knobBegin();
  if (!maint && !DEMO_MODE && S.audio) webAudioBegin();
  if (maint) {                                      // update mode: no screen buffers, no radio link
    halSetRotation(S.rot);
    computeLayout(S.rot);
    halSetPanelOpts(S.invert, S.swapRB);
    runMaintenance(maint);
  }
  applyRotation();
  halSetPanelOpts(S.invert, S.swapRB);
  initMacroDefaults();
  for (int i = 0; i < NBANDS; i++) bandMem[i] = BANDS[i].def;
  for (int i = 0; i < HIST; i++) { hist[i] = DB_MIN; histTx[i] = false; }
  for (int i = 0; i < C_COUNT; i++) CTL[i].isFloat = CTL[i].maxV <= 1.0f;
  if (DEMO_MODE) { demoControls(); strcpy(myCall, "N0CALL"); strcpy(myGrid, "EM15"); demoSpots(); demoHeard(); demoSolar(); supplyV = 13.8f; supplyA = 2.1f; supplyOk = true; }
  for (int i = 0; i < FFT_N; i++) win[i] = 0.5f * (1.0f - cosf(2.0f * (float)M_PI * i / (FFT_N - 1)));

  // escape hatch during the splash:
  //   tap         -> landscape + open SETUP
  //   hold 3 s    -> touch calibration
  Serial.printf("[boot] screen %dx%d, splash shown\n", (int)tft.width(), (int)tft.height());
  splash("tap: reset rotation   hold: calibrate");
  bool rescue = false, calibrate = false;
  uint32_t t0 = millis();
  int trx, try_;
  while (millis() - t0 < 1800) { if (halTouchRaw(trx, try_)) { rescue = true; break; } delay(20); }
  if (rescue) {
    S.rot = 1;
    saveSettings();
    applyRotation();
    uint32_t held = millis();
    while (halTouchRaw(trx, try_)) {
      if (!calibrate && millis() - held > 3000) { calibrate = true; splash("release to start calibration"); }
      delay(20);
    }
    delay(150);
  }

  if (!DEMO_MODE) {
    splash(wifiConfigured() ? ("Connecting to " + S.ssid).c_str() : "Wi-Fi not set up");
    Serial.printf("[boot] starting Wi-Fi (%s)\n", wifiConfigured() ? "set up" : "not set up yet");
    startNetwork();
    Serial.println("[boot] Wi-Fi started");
    xTaskCreatePinnedToCore(tciTask, "tci", 6144, nullptr, 1, &tciTaskH, 0);
    xTaskCreatePinnedToCore(consoleTask, "console", 4096, nullptr, 1, &conTaskH, 0);
    xTaskCreatePinnedToCore(spotTask, "spots", lowMem() ? 7168 : 12288, nullptr, 1, &spotTaskH, 0);
    uint32_t t1 = millis();
    while (wifiConfigured() && WiFi.status() != WL_CONNECTED && millis() - t1 < 8000) delay(100);
  }

  // boards without a tested touch default ask for the four taps once
  if (TOUCH_CAL_REQUIRED && !S.calValid) calibrate = true;

  Serial.printf("[boot] opening %s\n", calibrate ? "touch calibration" : (maintShowSetup || rescue || (!DEMO_MODE && !wifiConfigured())) ? "SETUP" : "the main screen");
  if (calibrate) startCalibration();
  else if (maintShowSetup) { setupPage = setupPos(R_FW) / SETUP_PER_PAGE; showSetup(); }
  else if (rescue || (!DEMO_MODE && !wifiConfigured())) showSetup();
  else showMain();
}

#if HAL_KIND == HAL_TAB5
// The Tab5's Wi-Fi is an ESP32-C6 running Espressif's ESP-Hosted firmware. If it is older
// than what this build expects, fetch the matching radio firmware and restart once.
void checkRadioUpdate() {
  static bool done = false;
  if (done || WiFi.status() != WL_CONNECTED) return;
  done = true;
  if (!hostedHasUpdate()) return;
  splash("Updating the Wi-Fi radio, please wait");
  Serial.printf("ESP-Hosted radio update from %s\n", hostedGetUpdateURL());
  if (updateEspHostedSlave()) {
    splash("Radio updated, restarting");
    delay(1500);
    ESP.restart();
  }
  showMain();
}
#else
void checkRadioUpdate() {}
#endif

void loop() {
  static uint32_t memAt = 0;
  if (millis() - memAt > 60000) { memAt = millis(); memReport("running"); }
  spriteLoanPoll();
  handleTouch();
  checkRadioUpdate();
  pollSerialCmd();
  pollWeb();

  // every screen: TX, SWR and the guards must be seen wherever the operator is
  if (screen != SCR_CAL && screen != SCR_OTA) pollRig();
  swrGuardPoll();
  if (screen == SCR_HEARD && heardDirty) drawHeard();
  if (screen == SCR_SPOTS && spotGen != splGen && millis() - splDrawn > 2000) drawSpotList();
  if (screen == SCR_COND && (solarDirty || millis() - condDrawn > 60000)) drawCond();   // the grayline moves
  if (solarDirty && screen != SCR_COND) { solarDirty = false; if (screen == SCR_MAIN) dSub = true; }
  dimPoll();
  knobPoll();
  if (supplyDirty) { supplyDirty = false; if (screen == SCR_MAIN) dSub = true; }
  if (webAudioPoll()) { if (screen == SCR_MAIN) dHeader = dSub = true; if (screen == SCR_SETUP) drawSetupRow(R_AUDIO); }
  if (relayoutDirty) { relayoutDirty = false; applyRotation(); }
  if (themeDirty) { themeDirty = false; applyTheme(S.night); redrawCurrentScreen(); }
  if (otaDirty) { otaDirty = false; dSub = true; if (screen == SCR_SETUP) drawSetupRow(R_FW); }
  if (otaCheckReq && otaLowMem()) otaCheckLowMem();
  if (otaInstallReq) {
    otaInstallReq = false;
    if (otaLowMem() && otaState == OTA_AVAIL) maintRestart(MAINT_INSTALL, "Restarting to install the update");
    else otaInstall();
  }

  // waterfall lines
  if (DEMO_MODE) {
    static uint32_t lastDemo = 0;
    if (S.wf && millis() - lastDemo >= WF_LINE_MS) { lastDemo = millis(); demoRow(); }
    demoCw();
  } else if (fftPending) {
    fftToRow();
  }

  bool wm = wfMode();
  if (screen == SCR_MAIN && wm != lastWfMode) { dScope = true; dSub = true; }

  if (panelCtl >= 0 && millis() - panelTouched > 8000) closePanel();
  static int lastFam = -1;
  if (modeFamily() != lastFam) { lastFam = modeFamily(); pageIdx = 0; closePanel(); dCtl = true; }

  // decoders
  if (DEMO_MODE) demoDecodes(); else pollUdp();
  static uint32_t lastDecDraw = 0;
  if (screen == SCR_DECODES && ft8Dirty && millis() - lastDecDraw > 300) {
    lastDecDraw = millis();
    drawDecodes();
    ft8Dirty = false;
  }
  static uint32_t lastCwCount = 0;
  if (cwOn && cwOutCount != lastCwCount && screen == SCR_MAIN && panelCtl < 0) {
    lastCwCount = cwOutCount;
    if (!wfMode()) dScope = true;               // the waterfall redraws the strip by itself
  }
  static bool lastTci = false;
  if (tciUp != lastTci) { lastTci = tciUp; dCtl = true; }
  if (jmodeChanged) {
    jmodeChanged = false;
    dHeader = dSub = dCtl = true;
    if (screen == SCR_DECODES) ft8Dirty = true;
    if (screen == SCR_MACROS) macroDirty = true;
  }
  if (screen == SCR_MACROS) {
    if (macroDirty) drawMacros();
    else if (rig.ptt != lastMacroPtt) { lastMacroPtt = rig.ptt; drawMacroTitle(); }
  }
  if (ctlTciDirty) { ctlTciDirty = false; dCtl = dSub = true; if (panelCtl >= 0) dPanel = true; }

  static uint32_t lastSec = 0;
  if (millis() - lastSec > 1000) {
    lastSec = millis();
    if (screen == SCR_MAIN) {
      // the status line redraws when something in it changes; here only the clock's minute
      // and the Wi-Fi state, which nothing else reports
      static int lastMin = -1;
      static bool lastWifi = false;
      time_t now = time(nullptr);
      int mn = now > 1700000000 ? (int)(now / 60) : -1;
      bool wifi = WiFi.status() == WL_CONNECTED;
      if (mn != lastMin || wifi != lastWifi) { lastMin = mn; lastWifi = wifi; dSub = true; }
      if (cwOn) dCtl = true;
    }
    if (screen == SCR_SETUP) { drawSetupStatus(); if (resetArmedAt && millis() - resetArmedAt > 4000) { resetArmedAt = 0; drawSetupRow(R_RESET); } }
    if (!DEMO_MODE && !ntpStarted && WiFi.status() == WL_CONNECTED) { configTzTime(LOCAL_TZ, NTP_SERVER); ntpStarted = true; }
    updateLed();
  }

  if (screen == SCR_MAIN) {
    redrawMain();
    lastWfMode = wm;
  }
}
