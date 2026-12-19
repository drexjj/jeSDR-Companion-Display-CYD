// Macros screen (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ----- layout -----
const int MAC_DX_H = 28;
const int MAC_BOT_H = 34;
int macroCols() { return L.portrait ? 2 : 4; }
int macroRows() { return L.portrait ? 4 : 2; }
int macroTop() { return TITLE_H + (macroHasDx() ? MAC_DX_H + 6 : 4); }

Rect macroCell(int i) {
  int top = macroTop(), bot = L.H - MAC_BOT_H - 4;
  int cols = macroCols(), rows = macroRows();
  int cw = (L.W - 4) / cols, ch = (bot - top) / rows;
  Rect r = {(int16_t)(2 + (i % cols) * cw + 1), (int16_t)(top + (i / cols) * ch + 1), (int16_t)(cw - 2), (int16_t)(ch - 2)};
  return r;
}

Rect dxCallRect() { Rect r = {2, (int16_t)(TITLE_H + 3), (int16_t)((L.W - 8) * 62 / 100), MAC_DX_H}; return r; }
Rect dxRstRect() {
  Rect c = dxCallRect();
  Rect r = {(int16_t)(c.x + c.w + 4), c.y, (int16_t)(L.W - c.w - 8), MAC_DX_H};
  return r;
}
Rect macroTypeBtn() {
  int w = L.portrait ? 64 : 76;
  Rect r = {2, (int16_t)(L.H - MAC_BOT_H), (int16_t)w, (int16_t)(MAC_BOT_H - 2)};
  return r;
}

Rect macroMapBtn() {
  int w = L.portrait ? 52 : 64;
  Rect r = {(int16_t)(L.W - w - 2), (int16_t)(L.H - MAC_BOT_H), (int16_t)w, (int16_t)(MAC_BOT_H - 2)};
  return r;
}

// label + preview for cell i of the current set; false = empty cell
bool macroCellInfo(int i, char* label, int ll, char* preview, int pl, bool& hot) {
  hot = false;
  preview[0] = 0;
  switch (macroSet()) {
    case MS_CW: case MS_TEXT: {
      const char* raw = macroSet() == MS_CW ? cwMacro[i] : rtMacro[i];
      const char* text;
      macroSplit(raw, label, ll, &text);
      strncpy(preview, text, pl - 1);
      preview[pl - 1] = 0;
      return raw[0] != 0;
    }
    case MS_FT: {
      if (i >= 4) {                                 // editable FT macros
        const String& m = S.ftm[i - 4];
        if (!m.length()) {
          snprintf(label, ll, "M%d", i - 3);
          strncpy(preview, ftEdit ? "tap to edit" : "empty", pl - 1); preview[pl - 1] = 0;
          return true;
        }
        const char* text;
        macroSplit(m.c_str(), label, ll, &text);
        strncpy(preview, ftEdit ? "tap to edit" : text, pl - 1); preview[pl - 1] = 0;
        hot = ftEdit;
        return true;
      }
      const char* L8[4] = {"CQ", "HALT", "HUNT", "DECODES"};
      const char* P8[4] = {"call CQ next slot", "stop transmitting", "", "decode list"};
      strncpy(label, L8[i], ll - 1); label[ll - 1] = 0;
      strncpy(preview, i == 2 ? (ftHunt ? "on" : "off") : P8[i], pl - 1); preview[pl - 1] = 0;
      hot = (i == 1) || (i == 2 && ftHunt);
      return true;
    }
    case MS_VOICE: {
      const char* VK[8] = {"CQ", "QRZ", "73", "MSG 4", "MSG 5", "MSG 6", "MSG 7", "MSG 8"};
      strncpy(label, VK[i], ll - 1); label[ll - 1] = 0;
      snprintf(preview, pl, "voice keyer %d", i + 1);
      return true;
    }
  }
  return false;
}

void drawMacroTitle() {
  tft.fillRect(0, 0, L.W, TITLE_H, C_PANEL);
  tft.drawFastHLine(0, TITLE_H - 1, L.W, C_EDGE);
  tft.drawRoundRect(3, 4, 64, TITLE_H - 8, 5, C_ACCENT);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(C_ACCENT, C_PANEL);
  tft.drawString("Close", 35, TITLE_H / 2, 2);
  tft.fillRoundRect(L.W - 67, 4, 64, TITLE_H - 8, 5, C_RED);   // STOP, always available
  tft.setTextColor(C_TEXT, C_RED);
  tft.drawString("STOP", L.W - 35, TITLE_H / 2, 2);
  tft.setTextColor(C_TEXT, C_PANEL);
  tft.drawString(macroSetName(true), L.W / 2, 11, 2);
  char line[40];
  if (rig.ptt) {
    tft.setTextColor(C_RED, C_PANEL);
    tft.drawString("TRANSMITTING", L.W / 2, 26, 1);
  } else {
    if (macroSet() == MS_CW && CTL[C_WPM].known) snprintf(line, sizeof line, "%d wpm  %s", (int)CTL[C_WPM].value, myCall);
    else snprintf(line, sizeof line, "%s", myCall[0] ? myCall : "MYCALL not set in jeSDR");
    tft.setTextColor(myCall[0] ? C_DIM : C_AMBER, C_PANEL);
    tft.drawString(line, L.W / 2, 26, 1);
  }
}

void drawMacroBottom() {
  int y = L.H - MAC_BOT_H;
  tft.fillRect(0, y - 2, L.W, MAC_BOT_H + 2, C_BG);
  Rect r = macroTypeBtn();
  bool ft = macroSet() == MS_FT;
  bool en = ft || macroCanType();
  tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, C_PANEL);
  tft.drawRoundRect(r.x, r.y, r.w, r.h, 5, en ? C_ACCENT : C_GRID);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(en ? C_ACCENT : C_EDGE, C_PANEL);
  if (ft && ftEdit) {
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 5, C_ACCENT);
    tft.setTextColor(C_BG, C_ACCENT);
  }
  tft.drawString(ft ? (ftEdit ? "DONE" : "EDIT") : "TYPE", r.x + r.w / 2, r.y + r.h / 2, 2);
  Rect mb = macroMapBtn();                         // who heard me
  tft.fillRoundRect(mb.x, mb.y, mb.w, mb.h, 5, C_PANEL);
  tft.drawRoundRect(mb.x, mb.y, mb.w, mb.h, 5, C_ACCENT);
  tft.setTextColor(C_ACCENT, C_PANEL);
  tft.drawString("MAP", mb.x + mb.w / 2, mb.y + mb.h / 2, 2);
  tft.setTextDatum(MC_DATUM);
  int sx = r.x + r.w + 6, sw = mb.x - sx - 4;
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(macroStatus[0] ? C_TEXT : C_DIM, C_BG);
  String st = macroStatus[0] ? String(macroStatus) : String(macroCanType() ? "tap a macro or TYPE" : "");
  if (ft && ftEdit) st = "edit mode: tap M1-M4 to change them";
  tft.drawString(fitText(st, sw, 1), sx, y + MAC_BOT_H / 2 - 1, 1);
}

void drawMacroDx() {
  if (!macroHasDx()) return;
  Rect c = dxCallRect(), r = dxRstRect();
  tft.fillRect(0, TITLE_H, L.W, MAC_DX_H + 6, C_BG);
  const Rect* rs[2] = {&c, &r};
  const char* cap[2] = {"CALL", "RST"};
  String val[2] = {dxCall, dxRst};
  for (int i = 0; i < 2; i++) {
    const Rect& q = *rs[i];
    tft.fillRoundRect(q.x, q.y, q.w, q.h, 5, C_PANEL);
    tft.drawRoundRect(q.x, q.y, q.w, q.h, 5, C_EDGE);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(C_DIM, C_PANEL);
    int cw = tft.drawString(cap[i], q.x + 6, q.y + q.h / 2, 1);
    tft.setTextColor(val[i].length() ? C_TEXT : C_EDGE, C_PANEL);
    tft.drawString(val[i].length() ? val[i] : String("tap to enter"), q.x + 12 + cw, q.y + q.h / 2, 2);
  }
}

void drawMacros() {
  tft.fillScreen(C_BG);
  drawMacroTitle();
  drawMacroDx();
  int ms = macroSet();
  if (ms == MS_NONE || ms == MS_JS8) {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(C_DIM, C_BG);
    int cy = (TITLE_H + L.H - MAC_BOT_H) / 2;
    if (ms == MS_JS8) tft.drawString("JS8: use TYPE to send a message", L.W / 2, cy, 2);
    else {
      char t[48];
      snprintf(t, sizeof t, "No macros in %s", curMode());
      tft.drawString(t, L.W / 2, cy - 10, 2);
      tft.drawString("switch to CW, RTTY, PSK, FT8 or a voice mode", L.W / 2, cy + 10, 1);
    }
  } else {
    for (int i = 0; i < 8; i++) {
      Rect r = macroCell(i);
      char label[24], preview[100];
      bool hot;
      if (!macroCellInfo(i, label, sizeof label, preview, sizeof preview, hot)) {
        tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, C_GRID);
        continue;
      }
      bool stop = ms == MS_FT && i == 1;
      uint16_t fill = stop ? C_TXBG : (hot ? C_PASS : C_PANEL);
      uint16_t edge = stop ? C_RED : (hot ? C_GREEN : C_EDGE);
      tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, fill);
      tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, edge);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(stop ? C_RED : C_TEXT, fill);
      int font = textW(tft, label, 4) <= r.w - 8 ? 4 : 2;
      tft.drawString(label, r.x + r.w / 2, r.y + r.h / 2 - 7, font);
      tft.setTextColor(C_DIM, fill);
      tft.drawString(fitText(preview, r.w - 6, 1), r.x + r.w / 2, r.y + r.h / 2 + 14, 1);
    }
  }
  drawMacroBottom();
  macroDirty = false;
}

void showMacros() {
  screen = SCR_MACROS;
  panelCtl = -1;
  if (!DEMO_MODE) macroFetch = true;                // refresh from jeSDR every time
  lastMacroPtt = rig.ptt;
  drawMacros();
}

void onMacroCell(int i) {
  char label[24], preview[100];
  bool hot;
  if (!macroCellInfo(i, label, sizeof label, preview, sizeof preview, hot)) return;
  char status[64];
  // FT CQ / hunt on / free text and the voice keyer transmit; HALT, hunt off and DECODES don't
  bool txCell = (macroSet() == MS_FT && (i == 0 || (i == 2 && !ftHunt) || (i >= 4 && !ftEdit))) || macroSet() == MS_VOICE;
  if (txCell && !txAllowed(status, sizeof status)) { setMacroStatus(status); drawMacros(); return; }
  switch (macroSet()) {
    case MS_CW: case MS_TEXT: {
      const char* raw = macroSet() == MS_CW ? cwMacro[i] : rtMacro[i];
      const char* text;
      char lab[24], out[130], why[40];
      macroSplit(raw, lab, sizeof lab, &text);
      if (!expandMacro(text, out, sizeof out, why, sizeof why)) {
        snprintf(status, sizeof status, "%s: not sent, %s", lab, why);
        setMacroStatus(status);
        break;
      }
      macroSendText(out);
      break;
    }
    case MS_FT:
      if (i == 0) macroCommand("ft8 cq", "CQ: calling in the next slot");
      else if (i == 1) macroCommand("ft8 halt", "HALT sent");
      else if (i == 2) { ftHunt = !ftHunt; macroCommand(ftHunt ? "ft8 hunt on" : "ft8 hunt off", ftHunt ? "hunt on" : "hunt off"); }
      else if (i == 3) { showDecodes(); return; }
      else if (ftEdit) {                            // edit mode: open the macro on the keyboard
        ftEditIdx = i - 4;
        char t[48];
        snprintf(t, sizeof t, "FT macro %d   LABEL|text   e.g. TNX|TNX 73 GL", i - 3);
        showKeyboard(KT_FTMACRO, t, S.ftm[ftEditIdx]);
        return;
      } else {                                      // send the macro as FT free text
        const String& m = S.ftm[i - 4];
        if (!m.length()) { setMacroStatus("empty macro: tap EDIT to set it"); break; }
        const char* text;
        char lab[24], out[64], why[40], cmd[96];
        macroSplit(m.c_str(), lab, sizeof lab, &text);
        if (!expandMacro(text, out, sizeof out, why, sizeof why)) {
          snprintf(status, sizeof status, "%s: not sent, %s", lab, why);
          setMacroStatus(status);
          break;
        }
        for (char* q = out; *q; q++) *q = toupper(*q);
        snprintf(cmd, sizeof cmd, "ft8 text %s", out);
        snprintf(status, sizeof status, "free text: %.48s", out);
        macroCommand(cmd, status);
      }
      break;
    case MS_VOICE: {
      char cmd[16];
      snprintf(cmd, sizeof cmd, "vk play %d", i + 1);
      snprintf(status, sizeof status, "voice keyer %d (%s)", i + 1, label);
      macroCommand(cmd, status);
      break;
    }
  }
  drawMacros();
}

void onMacrosPress(int x, int y) {
  if (y < TITLE_H) {
    if (x < 72) { ftEdit = false; showMain(); }
    else if (x > L.W - 72) { macroStop(); drawMacroBottom(); }
    return;
  }
  if (macroHasDx()) {
    if (inRect(x, y, dxCallRect())) { showKeyboard(KT_DXCALL, "Call sign of the station you're working", dxCall); return; }
    if (inRect(x, y, dxRstRect())) { showKeyboard(KT_RST, "Report to send ({RST})", dxRst); return; }
  }
  if (inRect(x, y, macroMapBtn())) { showHeard(); return; }
  if (inRect(x, y, macroTypeBtn()) && macroSet() == MS_FT) {
    ftEdit = !ftEdit;
    macroStatus[0] = 0;
    drawMacros();
    return;
  }
  if (inRect(x, y, macroTypeBtn())) {
    if (macroCanType()) showKeyboard(KT_MTEXT, String("Text to send in ") + curMode(), "");
    return;
  }
  int ms = macroSet();
  if (ms == MS_NONE || ms == MS_JS8) return;
  for (int i = 0; i < 8; i++)
    if (inRect(x, y, macroCell(i))) { onMacroCell(i); return; }
}
