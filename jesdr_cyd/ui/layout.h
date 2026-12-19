// Screen layout for each rotation (part of the firmware build unit: included by main.cpp, in order)
#pragma once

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
