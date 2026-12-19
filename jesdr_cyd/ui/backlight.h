// Backlight and dimming (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Backlight: brightness, and dimming after a while without a touch
// ============================================================================
const uint8_t DIM_LEVEL = 12;                 // dimmed backlight, out of 255
uint32_t lastActivity = 0;
bool dimmed = false;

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
