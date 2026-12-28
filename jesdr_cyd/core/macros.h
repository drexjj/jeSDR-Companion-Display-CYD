// Macros: sending them to jeSDR (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Macros screen (full screen)
//
// CW ............ jeSDR's CW macros CWM1-8, sent with "cwtext <text>"
// RTTY/PSK/JTTY . jeSDR's RTTY/PSK macros RTM1-8, sent with "<mode> send <text>"
// FT8/FT4/FT2 ... CQ, HALT, HUNT, DECODES, plus four editable free-text macros
//                 M1-M4 ("ft8 cq|halt|hunt", "ft8 text <text>")
// voice ......... voice keyer messages 1-8 ("vk play N")
// {MYCALL} and {MYGRID} come from jeSDR; {CALL} and {RST} from the fields on top.
// The display fills the variables in itself and refuses to send a macro with an
// empty or unknown one. STOP sends the mode's stop command and "rx".
// ============================================================================
enum MacroSetId { MS_NONE, MS_CW, MS_TEXT, MS_FT, MS_VOICE, MS_JS8 };
char macroStatus[64] = "";
bool ftHunt = false;
bool lastMacroPtt = false;

int macroSet() {
  const char* m = curMode();
  if (!strncmp(m, "CW", 2)) return MS_CW;
  if (!strcmp(m, "RTTY") || !strcmp(m, "PSK") || !strcmp(m, "JTTY")) return MS_TEXT;
  if (!strncmp(m, "FT", 2)) return MS_FT;
  if (!strcmp(m, "USB") || !strcmp(m, "LSB") || !strcmp(m, "AM") || !strcmp(m, "FM")) return MS_VOICE;
  if (!strcmp(m, "JS8")) return MS_JS8;
  return MS_NONE;
}

String macroSetName(bool longForm) {
  switch (macroSet()) {
    case MS_CW:    return longForm ? "CW MACROS" : "CW";
    case MS_TEXT:  return longForm ? String(curMode()) + " MACROS" : String(curMode());
    case MS_FT:    return longForm ? String(curMode()) + " CONTROL" : String(curMode());
    case MS_VOICE: return longForm ? "VOICE KEYER" : "VK";
    case MS_JS8:   return longForm ? "JS8" : "JS8";
  }
  return longForm ? "MACROS" : "--";
}

bool macroHasDx() { int m = macroSet(); return m == MS_CW || m == MS_TEXT; }
bool macroCanType() { int m = macroSet(); return m == MS_CW || m == MS_TEXT || m == MS_JS8; }

void setMacroStatus(const char* t) {
  strncpy(macroStatus, t, sizeof macroStatus - 1);
  macroStatus[sizeof macroStatus - 1] = 0;
}

void macroSplit(const char* raw, char* label, int ll, const char** text) {
  const char* bar = strchr(raw, '|');
  if (bar) {
    int n = min((int)(bar - raw), ll - 1);
    memcpy(label, raw, n);
    label[n] = 0;
    *text = bar + 1;
  } else {
    strncpy(label, raw, ll - 1);
    label[ll - 1] = 0;
    *text = raw;
  }
}

// fills in {MYCALL} {MYGRID} {CALL} {RST}; false + reason if one is empty or unknown
bool expandMacro(const char* in, char* out, int cap, char* why, int wcap) {
  int o = 0;
  why[0] = 0;
  while (*in && o < cap - 1) {
    if (*in == '{') {
      const char* e = strchr(in, '}');
      if (e) {
        char var[16];
        int n = min((int)(e - in - 1), 15);
        memcpy(var, in + 1, n);
        var[n] = 0;
        const char* val = nullptr;
        if (!strcasecmp(var, "MYCALL")) val = myCall;
        else if (!strcasecmp(var, "MYGRID")) val = myGrid;
        else if (!strcasecmp(var, "CALL")) val = dxCall.c_str();
        else if (!strcasecmp(var, "RST")) val = dxRst.c_str();
        if (!val) { snprintf(why, wcap, "{%s} is unknown", var); return false; }
        if (!*val) { snprintf(why, wcap, "{%s} is empty", var); return false; }
        while (*val && o < cap - 1) out[o++] = *val++;
        in = e + 1;
        continue;
      }
    }
    out[o++] = *in++;
  }
  out[o] = 0;
  return true;
}

void modeLower(char* out, int cap) {
  int k = 0;
  for (const char* p = curMode(); *p && k < cap - 1; p++) out[k++] = tolower(*p);
  out[k] = 0;
}

// send text in the current mode (macro or typed)
void macroSendText(const char* text) {
  if (hpsdrMode()) {                              // an HPSDR radio: CW from the display's own keyer
    char why[48];
    if (macroSet() != MS_CW) { setMacroStatus("this needs jeSDR (CW works here)"); return; }
    if (!txAllowed(why, sizeof why)) { setMacroStatus(why); return; }
    char up[130];
    int k = 0;
    for (const char* p = text; *p && k < 129; p++) up[k++] = toupper(*p);
    up[k] = 0;
    hp::cwSend(up);
    char t[64];
    snprintf(t, sizeof t, "sending %d wpm: %.40s", (int)hp::wpm, up);
    setMacroStatus(t);
    return;
  }
  if (!DEMO_MODE && !consoleOk) { setMacroStatus("jeSDR console not reachable"); return; }
  char why[48];
  if (!txAllowed(why, sizeof why)) { setMacroStatus(why); return; }
  char cmd[160], m[8];
  int ms = macroSet();
  if (ms == MS_CW) {
    char up[130];
    int k = 0;
    for (const char* p = text; *p && k < 129; p++) up[k++] = toupper(*p);
    up[k] = 0;
    snprintf(cmd, sizeof cmd, "cwtext %s", up);
  } else if (ms == MS_TEXT || ms == MS_JS8) {
    modeLower(m, sizeof m);
    snprintf(cmd, sizeof cmd, "%s send %s", m, text);
  } else {
    return;
  }
  if (DEMO_MODE) { char t[64]; snprintf(t, sizeof t, "demo: %.54s", text); setMacroStatus(t); return; }
  consoleQueue(cmd);
  char t[64];
  snprintf(t, sizeof t, "sent: %.56s", text);
  setMacroStatus(t);
}

void macroCommand(const char* cmd, const char* status) {
  if (hpsdrMode()) { setMacroStatus("this needs jeSDR"); return; }
  if (!DEMO_MODE && !consoleOk) { setMacroStatus("jeSDR console not reachable"); return; }
  if (!DEMO_MODE) consoleQueue(cmd);
  setMacroStatus(status);
}

void macroStop() {
  if (hpsdrMode()) { hp::cwStop(); webAudioPtt(false); setMacroStatus("stopped"); return; }
  char cmd[24], m[8];
  switch (macroSet()) {
    case MS_CW:    strcpy(cmd, "cwstop"); break;
    case MS_FT:    strcpy(cmd, "ft8 halt"); break;
    case MS_VOICE: strcpy(cmd, "vk stop"); break;
    case MS_JS8:   strcpy(cmd, "js8 halt"); break;
    case MS_TEXT:  modeLower(m, sizeof m); snprintf(cmd, sizeof cmd, "%s stop", m); break;
    default:       cmd[0] = 0; break;
  }
  if (!DEMO_MODE) {
    if (cmd[0]) consoleQueue(cmd);
    consoleQueue("rx");                             // un-key, whatever keyed it
  }
  setMacroStatus("STOP sent");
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

// What a tap on macro cell i does, for every screen version: sends it (CW and RTTY text, FT8
// commands and free text, the voice keyer) and sets macroStatus. Returns what the screen must do
// next: MR_DONE redraw the macros, MR_DECODES open the decode list, MR_EDIT_FT edit FT macro
// ftEditIdx on the keyboard.
enum { MR_DONE, MR_DECODES, MR_EDIT_FT };
int macroRun(int i) {
  char label[24], preview[100];
  bool hot;
  if (!macroCellInfo(i, label, sizeof label, preview, sizeof preview, hot)) return MR_DONE;
  char status[64];
  // FT CQ / hunt on / free text and the voice keyer transmit; HALT, hunt off and DECODES don't
  bool txCell = (macroSet() == MS_FT && (i == 0 || (i == 2 && !ftHunt) || (i >= 4 && !ftEdit))) || macroSet() == MS_VOICE;
  if (txCell && !txAllowed(status, sizeof status)) { setMacroStatus(status); return MR_DONE; }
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
      else if (i == 3) return MR_DECODES;
      else if (ftEdit) {                            // edit mode: open the macro on the keyboard
        ftEditIdx = i - 4;
        return MR_EDIT_FT;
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
  return MR_DONE;
}
