// Text fitting and the status LED (part of the firmware build unit: included by main.cpp, in order)
#pragma once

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

