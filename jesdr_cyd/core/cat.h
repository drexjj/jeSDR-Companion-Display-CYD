// CAT over the network, for the HL2 build: a server on TCP port 4532 that speaks rigctld's
// protocol, so anything that uses Hamlib can follow and set the Tab5: WSJT-X, JTDX, loggers
// (Log4OM, N1MM's Hamlib bridge...), GridTracker... In the program, the rig is Hamlib's
// "NET rigctl" (model 2), at <the Tab5's address>:4532.
//
// What it does: the frequency (VFO A), the mode and filter width, PTT (it keys the Tab5's own
// microphone path: the PC's audio doesn't reach the radio), split with VFO B, the S-meter. The
// network task only reads; every change goes to the screen's task (catPoll), as a tap would.
// SETUP > CAT server turns it on; two programs at once.
// (part of the firmware build unit: included by main.cpp)
#pragma once

#if HPSDR_OK
namespace cat {
WiFiServer srv(4532);
WiFiClient cl[2];
String line[2];
TaskHandle_t taskH = nullptr;
volatile bool on = false;
volatile int nClients = 0;

// changes, for the screen's task
struct Want { uint8_t kind; uint32_t hz; int n; char mode[10]; };   // kind: F M T S I
QueueHandle_t q = nullptr;
void want(uint8_t kind, uint32_t hz, int n, const char* mode = "") {
  Want w = {kind, hz, n, ""};
  strlcpy(w.mode, mode, sizeof w.mode);
  if (q) xQueueSend(q, &w, 0);
}

// Hamlib's names for our modes, and back
const char* hamMode() {
  const char* m = curMode();
  if (!strcmp(m, "DIGI")) return "PKTUSB";
  if (!strcmp(m, "USB") || !strcmp(m, "LSB") || !strcmp(m, "CW") || !strcmp(m, "CWR") || !strcmp(m, "AM") || !strcmp(m, "FM")) return m;
  return "USB";
}
const char* ourMode(const char* h) {
  if (!strcmp(h, "PKTUSB") || !strcmp(h, "PKTFM")) return "DIGI";
  if (!strcmp(h, "PKTLSB")) return "LSB";
  if (!strcmp(h, "USB") || !strcmp(h, "LSB") || !strcmp(h, "CW") || !strcmp(h, "CWR") || !strcmp(h, "AM") || !strcmp(h, "FM")) return h;
  return nullptr;
}

// what Hamlib's NET rigctl reads when it opens (protocol 0, as gqrx and SDR++ answer)
const char DUMP[] =
  "0\n2\n2\n"
  "100000.000000 60000000.000000 0x1ff -1 -1 0x3 0x0\n0 0 0 0 0 0 0\n"
  "1800000.000000 30000000.000000 0x1ff 1000 5000 0x3 0x0\n0 0 0 0 0 0 0\n"
  "0x1ff 1\n0x1ff 10\n0x1ff 100\n0 0\n"
  "0x0c 2700\n0x0c 1800\n0x0c 3000\n0x82 500\n0x82 250\n0x82 1200\n0x01 6000\n0x01 4000\n0x02 10000\n0 0\n"
  "2000\n2000\n0\n0\n"
  "0 0 0 0 0 0 0\n0 0 0 0 0 0 0\n"
  "0x0\n0x0\n0x40000000\n0x0\n0x0\n0x0\n";

// one command line; the reply goes back on c
void handle(WiFiClient& c, String s) {
  s.trim();
  if (!s.length()) return;
  if (s[0] == '+' || s[0] == ';' || s[0] == '|' || s[0] == ',') s.remove(0, 1);   // (extended forms: answered plainly)
  String cmd = s, arg1, arg2;
  int sp = s.indexOf(' ');
  if (sp > 0) {
    cmd = s.substring(0, sp);
    String rest = s.substring(sp + 1); rest.trim();
    int sp2 = rest.indexOf(' ');
    arg1 = sp2 > 0 ? rest.substring(0, sp2) : rest;
    arg2 = sp2 > 0 ? rest.substring(sp2 + 1) : "";
    arg2.trim();
  }
  char b[96];
  auto ok = [&]() { c.print("RPRT 0\n"); };
  auto is = [&](const char* sh, const char* lng) { return cmd == sh || cmd == lng; };
  if (is("f", "\\get_freq")) { snprintf(b, sizeof b, "%lu\n", (unsigned long)rig.freq); c.print(b); }
  else if (is("F", "\\set_freq")) {
    double hz = atof(arg1.c_str());
    if (hz < 100000 || hz > 60000000) { c.print("RPRT -1\n"); return; }
    want('F', (uint32_t)(hz + 0.5), 0); ok();
  }
  else if (is("m", "\\get_mode")) { snprintf(b, sizeof b, "%s\n%d\n", hamMode(), rig.passband); c.print(b); }
  else if (is("M", "\\set_mode")) {
    const char* m = ourMode(arg1.c_str());
    if (!m) { c.print("RPRT -1\n"); return; }
    want('M', 0, arg2.length() ? arg2.toInt() : -1, m); ok();
  }
  else if (is("t", "\\get_ptt")) { snprintf(b, sizeof b, "%d\n", rig.ptt ? 1 : 0); c.print(b); }
  else if (is("T", "\\set_ptt")) { want('T', 0, arg1.toInt() ? 1 : 0); ok(); }
  else if (is("v", "\\get_vfo")) c.print("VFOA\n");
  else if (is("V", "\\set_vfo")) ok();
  else if (is("s", "\\get_split_vfo")) { snprintf(b, sizeof b, "%d\nVFOB\n", CTL[C_SPLIT].on ? 1 : 0); c.print(b); }
  else if (is("S", "\\set_split_vfo")) { want('S', 0, arg1.toInt() ? 1 : 0); ok(); }
  else if (is("i", "\\get_split_freq")) { snprintf(b, sizeof b, "%lu\n", (unsigned long)(splitTxHz ? splitTxHz : rig.freq)); c.print(b); }
  else if (is("I", "\\set_split_freq")) {
    double hz = atof(arg1.c_str());
    if (hz < 100000 || hz > 60000000) { c.print("RPRT -1\n"); return; }
    want('I', (uint32_t)(hz + 0.5), 0); ok();
  }
  else if (is("x", "\\get_split_mode")) { snprintf(b, sizeof b, "%s\n%d\n", hamMode(), rig.passband); c.print(b); }
  else if (is("X", "\\set_split_mode")) ok();
  else if (is("l", "\\get_level")) {
    if (arg1 == "STRENGTH") snprintf(b, sizeof b, "%d\n", rig.strength);   // dB over S9, as Hamlib has it
    else snprintf(b, sizeof b, "0\n");
    c.print(b);
  }
  else if (is("j", "\\get_rit")) { snprintf(b, sizeof b, "%d\n", ritNow()); c.print(b); }
  else if (is("z", "\\get_xit")) { snprintf(b, sizeof b, "%d\n", xitNow()); c.print(b); }
  else if (cmd == "\\chk_vfo") c.print("0\n");
  else if (cmd == "\\dump_state") c.print(DUMP);
  else if (cmd == "\\get_powerstat") c.print("1\n");
  else if (cmd == "\\get_lock_mode") c.print("0\n");
  else if (is("q", "Q") || cmd == "\\quit") c.stop();
  else c.print("RPRT -11\n");                     // not something this rig does
}

void task(void*) {
  bool listening = false;
  for (;;) {
    if (!on) {
      for (auto& k : cl) if (k) k.stop();
      if (listening) { srv.end(); listening = false; }
      nClients = 0;
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!listening) { srv.begin(); srv.setNoDelay(true); listening = true; Serial.println("[cat] listening on port 4532 (Hamlib NET rigctl)"); }
    WiFiClient n = srv.accept();
    if (n) {
      int slot = -1;
      for (int i = 0; i < 2; i++) if (!cl[i].connected()) { slot = i; break; }
      if (slot < 0) { n.print("RPRT -6\n"); n.stop(); }
      else { cl[slot] = n; cl[slot].setNoDelay(true); line[slot] = ""; Serial.printf("[cat] %s connected\n", n.remoteIP().toString().c_str()); }
    }
    int cnt = 0;
    for (int i = 0; i < 2; i++) {
      if (!cl[i].connected()) continue;
      cnt++;
      int budget = 512;
      while (cl[i].available() && budget--) {
        char ch = (char)cl[i].read();
        if (ch == '\n') { handle(cl[i], line[i]); line[i] = ""; }
        else if (line[i].length() < 120) line[i] += ch;
      }
    }
    nClients = cnt;
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}
}  // namespace cat

void catEnable(bool on) {
  cat::on = on;
  if (on && !cat::taskH) {
    cat::q = xQueueCreate(16, sizeof(cat::Want));
    xTaskCreatePinnedToCore(cat::task, "cat", 5120, nullptr, 1, &cat::taskH, 0);
  }
}
String catClients() {
  int n = cat::nClients;
  return n ? String(", ") + n + (n == 1 ? " program connected" : " programs connected") : String("");
}
// the changes asked for, on the screen's task
void catPoll() {
  if (!cat::q) return;
  cat::Want w;
  while (xQueueReceive(cat::q, &w, 0) == pdTRUE) {
    switch (w.kind) {
      case 'F': if (!locked && w.hz != rig.freq) setFreq(w.hz); break;
      case 'M':
        if (strcmp(curMode(), w.mode)) setMode(w.mode);
        if (w.n > 0 && w.n != rig.passband) { rig.passband = constrain(w.n, 50, 15000); pbShift = 0; dSub = dCtl = dScope = true; }
        break;
      case 'T': webAudioPtt(w.n != 0); dHeader = true; break;
      case 'S':
        if ((w.n != 0) != CTL[C_SPLIT].on) {
          CTL[C_SPLIT].on = w.n != 0; CTL[C_SPLIT].known = true;
          if (CTL[C_SPLIT].on && !splitTxHz) splitTxHz = rig.freq;
          applyHpFreqs(); dSub = dCtl = dScope = true;
        }
        break;
      case 'I': splitTxHz = w.hz; applyHpFreqs(); dSub = dCtl = dScope = true; break;
    }
  }
}
#else
void catEnable(bool) {}
String catClients() { return ""; }
void catPoll() {}
#endif
