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
  if (!DEMO_MODE && !consoleOk) { setMacroStatus("jeSDR console not reachable"); return; }
  if (!DEMO_MODE) consoleQueue(cmd);
  setMacroStatus(status);
}

void macroStop() {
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
