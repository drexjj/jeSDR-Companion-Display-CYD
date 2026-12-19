// M5Stack Tab5: display, touch, backlight and power through M5Stack's own libraries
// (M5Unified and M5GFX). They know all three Tab5 panels (ILI9881C, ST7121, ST7123) and their
// touch controllers. Used instead of display_hal.h when the build defines UI_TAB5.
#pragma once
#include <M5Unified.h>
#include "boards.h"

// the screen, under the name the rest of the firmware uses
static m5gfx::M5GFX& tft = M5.Display;

bool halSpritePsram() { return true; }                 // 32 MB of PSRAM
void halSetBrightness(uint8_t v) { M5.Display.setBrightness(v); }
void halSetPanelOpts(bool, bool) {}                    // only the SPI panels need these

// ---- touch ----
// The ST7121/ST7123 controller on some units reports a large phantom contact (area 17..32) in
// the middle of a long edge of the panel, which in landscape is the top or bottom edge of the
// screen; qmx-panadapter found a small one on the same edges. Fingertips read area 2..16.
// Contacts on the outermost rows, or palm-sized, are not touches.
struct T5Touch { bool down; int x, y, size; };
static uint32_t t5Dropped = 0;

T5Touch t5ReadTouch() {
  T5Touch t = {false, 0, 0, 0};
  int n = M5.Touch.getCount();
  for (int i = 0; i < n; i++) {
    auto d = M5.Touch.getDetail(i);
    if (!d.isPressed()) continue;
    if (d.y <= 2 || d.y >= HAL_LH - 3 || d.size >= 24) { t5Dropped++; continue; }
    t.down = true; t.x = d.x; t.y = d.y; t.size = d.size;
    break;
  }
  return t;
}
