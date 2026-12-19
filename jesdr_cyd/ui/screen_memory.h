// Screen buffers: rotation, and lending them out so HTTPS fits on boards without PSRAM (part of the firmware build unit: included by main.cpp, in order)
#pragma once

void applyRotation() {
  halSetRotation(S.rot);
  computeLayout(S.rot);
  allocSprites();
  wfStatsInit = false;
  for (int i = 0; i < HAL_MAXW; i++) spec[i] = pkDb[i] = NAN;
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
