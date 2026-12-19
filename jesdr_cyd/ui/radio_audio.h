// Radio audio and push to talk (part of the firmware build unit: included by main.cpp, in order)
#pragma once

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
