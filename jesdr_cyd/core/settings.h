// Settings kept in NVS (part of the firmware build unit: included by main.cpp, in order)
#pragma once

Preferences prefs;
volatile bool themeDirty = false;               // night theme or brightness changed: redraw
volatile bool relayoutDirty = false;            // the screen's layout changed (the PTT button)
char knobMsg[64] = "";                          // why the tuning knob isn't running, for SETUP

// ============================================================================
// Settings (NVS)
// ============================================================================
// 96 and 192 kHz: HPSDR radios only (the HL2 then streams at that rate); jeSDR's IQ stream is 48 kHz wide.
// (Added at the end so a saved span keeps its meaning.)
const uint32_t SPANS[] = {48000, 24000, 12000, 6000, 96000, 192000};
const int NSPANS = sizeof(SPANS) / sizeof(SPANS[0]);
bool spanOk(int i) { return SPANS[i] <= 48000 || hpsdrMode(); }
int nextSpan(int i) {                             // the span a tap on SPAN goes to
  for (int k = 1; k <= NSPANS; k++) { int j = (i + k) % NSPANS; if (spanOk(j)) return j; }
  return 0;
}
const uint8_t ROT_ORDER[] = {1, 3, 0, 2};
// default FT macros (free text, sent with "ft8 text"); editable on the display and the web page
const char* FTM_DEFAULT[4] = {"TNX|TNX 73 GL", "QRZ|QRZ {MYCALL}", "QRT|QRT 73", "TEST|TEST {MYCALL}"};
const char* rotName(uint8_t r) {
  switch (r) { case 0: return "Portrait"; case 2: return "Portrait flip"; case 3: return "Landscape flip"; default: return "Landscape"; }
}

enum { RADIO_JESDR = 0, RADIO_HPSDR1 = 1 };   // SETUP's "Radio"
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
  uint8_t avgHp = 1;        // HPSDR: spectrum averaging, 0 off .. 3 high (AVG_K)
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
  uint8_t radio = 0;        // what the display talks to: RADIO_JESDR, or RADIO_HPSDR1 (a Hermes Lite 2 etc., directly)
  uint8_t agcHp = 5;        // HPSDR: the display's own AGC (2 FAST, 5 MED, 3 SLOW, 0 OFF)
  uint8_t driveHp = 50;     // HPSDR: TX drive, %
  uint8_t micHp = 50;       // HPSDR: microphone gain, % (-10..+30 dB)
  uint8_t wpmHp = 20;       // HPSDR: the keyer's speed
  int8_t smCal = 0;         // HPSDR: S-meter offset, dB (to match a known signal)
  uint8_t nrHp = 0, sqlHp = 0;        // HPSDR receiver: NR 0..10, squelch 0..100 %
  bool nbHp = false, anfHp = false;   //   noise blanker, auto-notch
  int16_t pbW[5] = {2700, 500, 6000, 10000, 2700};   // HPSDR: each mode's filter width (SSB, CW, AM, FM, DIGI)
  int16_t pbS[5] = {0, 0, 0, 0, 0};                  //   and shift, Hz
  // HPSDR transmit (SETUP's TX rows): speech processing, VOX, monitor, CW, TUNE, amplifier
  uint8_t compHp = 0;                  // COMP 0 (off) .. 10
  int8_t eqHp[3] = {0, 0, 0};          // TX EQ: 250 Hz, 1.2 kHz, 2.5 kHz, -12..+12 dB
  uint8_t voxHp = 0;                   // VOX: 0 off, 1..5 sensitivity
  uint16_t voxHangHp = 500;            // ms the VOX holds after speech
  uint8_t monHp = 0;                   // TX monitor, % (0 off)
  uint8_t keyHp = 0;                   // the HL2's key input: 0 off, 1 straight, 2 iambic, 3 iambic reversed
  uint8_t sideHp = 30;                 // CW sidetone, % (0 off)
  uint16_t hangHp = 300;               // CW break-in delay, ms
  uint8_t tunePwrHp = 25;              // TUNE drive, %
  uint8_t ampOcHp = 0;                 // amplifier keying on open-collector output 1..7 (0 off)
  uint8_t ampDlyHp = 30;               // ms from keying the amplifier to RF
  uint8_t driveBand[9] = {255, 255, 255, 255, 255, 255, 255, 255, 255};   // DRIVE per band (255: not set)
  uint8_t agcThrHp = 100;              // HPSDR: the AGC threshold, the most gain it gives, dB (60..120)
  struct Stack { uint32_t hz; char mode[8]; };
  Stack bstk[9][3] = {};               // HPSDR: band stacking, three per band (0 Hz: not used yet)
  uint8_t bidx[9] = {};                //   the one each band is on
  bool catHp = false;                  // HPSDR: the CAT server (rigctld's protocol, TCP port 4532)
  String call, grid;        // the station call and grid, kept here too (jeSDR keeps its own)
  bool usbPwr = false;      // Tab5: 5 V on the USB-A port (a USB knob, keyboard or mouse); off saves power and heat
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
  S.avgHp    = min((int)prefs.getUChar("avgHp", 1), 3);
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
  S.usbPwr    = prefs.getBool("usbPwr", false);
  S.radio     = HPSDR_OK ? RADIO_HPSDR1 : RADIO_JESDR;   // fixed by the build (protos.h)
  S.agcHp     = prefs.getUChar("agcHp", 5);
  S.driveHp   = min((int)prefs.getUChar("driveHp", 50), 100);
  S.micHp     = min((int)prefs.getUChar("micHp", 50), 100);
  S.wpmHp     = constrain((int)prefs.getUChar("wpmHp", 20), 5, 50);
  S.smCal     = constrain((int)prefs.getChar("smCal", 0), -40, 40);
  S.nrHp      = min((int)prefs.getUChar("nrHp", 0), 10);
  S.sqlHp     = min((int)prefs.getUChar("sqlHp", 0), 100);
  S.nbHp      = prefs.getBool("nbHp", false);
  S.anfHp     = prefs.getBool("anfHp", false);
  S.compHp    = min((int)prefs.getUChar("compHp", 0), 10);
  for (int i = 0; i < 3; i++) { char k[8]; snprintf(k, sizeof k, "eq%d", i); S.eqHp[i] = constrain((int)prefs.getChar(k, 0), -12, 12); }
  S.voxHp     = min((int)prefs.getUChar("voxHp", 0), 5);
  S.voxHangHp = constrain((int)prefs.getUShort("voxHang", 500), 100, 3000);
  S.monHp     = min((int)prefs.getUChar("monHp", 0), 100);
  S.keyHp     = min((int)prefs.getUChar("keyHp", 0), 3);
  S.sideHp    = min((int)prefs.getUChar("sideHp", 30), 100);
  S.hangHp    = constrain((int)prefs.getUShort("hangHp", 300), 50, 1000);
  S.tunePwrHp = constrain((int)prefs.getUChar("tunePwr", 25), 5, 100);
  S.ampOcHp   = min((int)prefs.getUChar("ampOc", 0), 7);
  S.ampDlyHp  = constrain((int)prefs.getUChar("ampDly", 30), 5, 200);
  if (prefs.getBytesLength("drvB") == sizeof S.driveBand) prefs.getBytes("drvB", S.driveBand, sizeof S.driveBand);
  S.agcThrHp  = constrain((int)prefs.getUChar("agcThr", 100), 60, 120);
  if (prefs.getBytesLength("bstk") == sizeof S.bstk) prefs.getBytes("bstk", S.bstk, sizeof S.bstk);
  if (prefs.getBytesLength("bidx") == sizeof S.bidx) prefs.getBytes("bidx", S.bidx, sizeof S.bidx);
  for (auto& r : S.bstk) for (auto& e : r) e.mode[7] = 0;
  for (auto& i : S.bidx) if (i > 2) i = 0;
  S.catHp     = prefs.getBool("catHp", false);
  if (prefs.getBytesLength("pbHp") == sizeof S.pbW + sizeof S.pbS) {
    int16_t b[10];
    prefs.getBytes("pbHp", b, sizeof b);
    for (int i = 0; i < 5; i++) { S.pbW[i] = constrain((int)b[i], 50, 15000); S.pbS[i] = constrain((int)b[5 + i], -3500, 3500); }
  }
  S.call      = prefs.getString("mycall", "");
  S.grid      = prefs.getString("mygrid", "");
  if (S.agcHp != 0 && S.agcHp != 2 && S.agcHp != 3 && S.agcHp != 5) S.agcHp = 5;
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
  if (SPANS[S.spanIdx] > 48000 && S.radio != RADIO_HPSDR1) S.spanIdx = 0;   // (96 and 192 kHz: HPSDR only)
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
  prefs.putUChar("avgHp", S.avgHp);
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
  prefs.putBool("usbPwr", S.usbPwr);
  prefs.putUChar("radio", S.radio);
  prefs.putUChar("agcHp", S.agcHp);
  prefs.putUChar("driveHp", S.driveHp);
  prefs.putUChar("micHp", S.micHp);
  prefs.putUChar("wpmHp", S.wpmHp);
  prefs.putChar("smCal", S.smCal);
  prefs.putUChar("nrHp", S.nrHp);
  prefs.putUChar("sqlHp", S.sqlHp);
  prefs.putBool("nbHp", S.nbHp);
  prefs.putBool("anfHp", S.anfHp);
  {
    int16_t b[10];
    for (int i = 0; i < 5; i++) { b[i] = S.pbW[i]; b[5 + i] = S.pbS[i]; }
    prefs.putBytes("pbHp", b, sizeof b);
  }
  prefs.putUChar("compHp", S.compHp);
  for (int i = 0; i < 3; i++) { char k[8]; snprintf(k, sizeof k, "eq%d", i); prefs.putChar(k, S.eqHp[i]); }
  prefs.putUChar("voxHp", S.voxHp);
  prefs.putUShort("voxHang", S.voxHangHp);
  prefs.putUChar("monHp", S.monHp);
  prefs.putUChar("keyHp", S.keyHp);
  prefs.putUChar("sideHp", S.sideHp);
  prefs.putUShort("hangHp", S.hangHp);
  prefs.putUChar("tunePwr", S.tunePwrHp);
  prefs.putUChar("ampOc", S.ampOcHp);
  prefs.putUChar("ampDly", S.ampDlyHp);
  prefs.putBytes("drvB", S.driveBand, sizeof S.driveBand);
  prefs.putUChar("agcThr", S.agcThrHp);
  prefs.putBytes("bstk", S.bstk, sizeof S.bstk);
  prefs.putBytes("bidx", S.bidx, sizeof S.bidx);
  prefs.putBool("catHp", S.catHp);
  prefs.putString("mycall", S.call);
  prefs.putString("mygrid", S.grid);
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
