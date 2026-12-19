// What the core needs from a screen. Every screen version (ui/ for the small boards and the
// CrowPanel, ui_tab5/ for the Tab5) provides exactly these; the core calls nothing else on the
// screen side, and reads or sets only the shared change flags in core/ (dHeader, dSub, solarDirty,
// supplyDirty, otaDirty, spotGen, heardDirty, jmodeChanged, themeDirty, relayoutDirty ...).
// (part of the firmware build unit: included by main.cpp before the parts)
#pragma once

// ---- start-up and the main loop ----
void uiSetup(uint32_t maint);      // screen, touch, splash; calls coreStartNetwork() when ready
void uiLoop();                     // touch, redraws, screen-specific polling
bool uiRigPollAllowed();           // false while a screen must not be disturbed (calibration, update)

// ---- requests from the web page, the serial port and the update code ----
void splash(const char* line);     // full-screen message (start-up, updates)
void showSetup();                  // open SETUP
void redrawCurrentScreen();        // settings changed: draw the current screen again
void applyRotation();              // rotation or layout changed
void startCalibration();           // touch calibration (or the touch test where none is needed)
void uiWaterfallReset();           // waterfall settings changed: start its statistics again
void otaInstall();                 // download and install an update, showing progress
void sendScreenSerial();           // screenshot over the serial port ("SCR")
void handleShotBmp();              // screenshot for the web page (/shot.bmp)

// ---- display hardware the settings touch (display_hal.h, or the Tab5's) ----
bool halSpritePsram();             // screen buffers live in PSRAM (false: a board without PSRAM)
void halSetBrightness(uint8_t v);  // backlight 0..255
void halSetPanelOpts(bool invert, bool swapRB);   // color inversion, red/blue swap (SPI panels)
void updateLed();                  // status LED (or whatever stands in for it) after PTT or link changes
uint8_t brightLevel();             // backlight level (0..255) for the brightness setting
void wakeScreen();                 // undim now (the dim time changed)
void knobBegin();                  // (re)start the tuning knob on its pins

// ---- radio audio over jeSDR's web interface (boards with a speaker and microphone) ----
const char* webAudioStatus();      // for the web page
void webAudioBegin();              // start the codec and the audio link
void webAudioPtt(bool on);         // key or unkey (the TX guard unkeys)
