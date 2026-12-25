// Settings kept in NVS (part of the firmware build unit: included by main.cpp, in order)
#pragma once

Preferences prefs;
volatile bool themeDirty = false;               // night theme or brightness changed: redraw
volatile bool relayoutDirty = false;            // the screen's layout changed (the PTT button)
char knobMsg[64] = "";                          // why the tuning knob isn't running, for SETUP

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
  uint8_t wfCon = 2;        // waterfall contrast: index into WF_CONTRAST (High)
  uint8_t bandPlan = 1;     // band-plan strip: 0 off, 1 auto (from grid), 2..4 = IARU region 1..3
  bool miles = true;        // FT8 list distances in miles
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
  uint8_t usbDiv = 2;       // Tab5 USB knob: key reports per click (many knobs send two)
  bool knRev = false;       // turn the other way
  bool audio = true;        // the speaker: radio audio both ways over jeSDR's web interface (Tab5)
  uint8_t vol = 50;         // speaker volume in the voice and CW modes, 0..100 %
  uint8_t volDig = 25;      // speaker volume in the data modes (FT8, RTTY, PSK, JS8 ...): often louder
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
void halTouchRecover();
uint32_t localTuneAt = 0;                   // last tune from this display (TCI echoes lag behind)
// the Tab5's own battery (INA226): level -1 = no battery or not read yet
int battPct = -1, battMv = 0, battMa = 0;
bool battChg = false, battDirty = false;
Rect battRect = {0, 0, 0, 0};               // where the badge was drawn, for taps
// Wi-Fi silent-connect watchdog
volatile uint32_t wifiEvtAt = 0;            // last Wi-Fi event of any kind
volatile bool wifiEvtSeen = false;
int wifiKicks = 0;
bool wifiStuck = false;
volatile float spkGain = 1.0f;         // the speaker gain the audio player uses (Tab5)
volatile bool audioHold = false;       // set while an update downloads: the audio link steps aside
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
  S.wfCon    = prefs.getUChar("wfcon", 2);
  S.bandPlan = prefs.getUChar("bplan", 1);
  S.miles    = prefs.getBool("miles", true);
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
  S.usbDiv    = constrain((int)prefs.getUChar("usbDiv", 2), 1, 3);
  S.knRev     = prefs.getBool("knRev", false);
#if defined(HAL_AUDIO_TAB5)
  S.audio     = prefs.getBool("audio", true);      // the Tab5's speaker plays the radio from the start
#else
  S.audio     = false;                            // no speaker on this board
#endif
  S.vol       = min((int)prefs.getUChar("spk", min((int)prefs.getUChar("vol", 5), 10) * 10), 100);
  S.volDig    = min((int)prefs.getUChar("spkd", 25), 100);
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
  if (S.wfCon > 3) S.wfCon = 2;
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
  prefs.putUChar("usbDiv", S.usbDiv);
  prefs.putBool("knRev", S.knRev);
  prefs.putBool("audio", S.audio);
  prefs.putUChar("spk", S.vol);
  prefs.putUChar("spkd", S.volDig);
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
