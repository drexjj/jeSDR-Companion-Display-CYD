// Hardware objects and theme colors (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Hardware
// ============================================================================
// display, touch and LED drivers for each board: display_hal.h / boards.h
lgfx::LGFX_Sprite sprFreq(&tft);
lgfx::LGFX_Sprite sprMeter(&tft);
lgfx::LGFX_Sprite sprScope(&tft);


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
