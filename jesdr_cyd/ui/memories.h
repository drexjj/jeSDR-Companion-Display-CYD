// Memory channels (part of the firmware build unit: included by main.cpp, in order)
#pragma once

// ============================================================================
// Memory channels: 24 frequency + mode memories kept on the display
// ============================================================================
const int MEM_PER_PAGE = 12, MEM_BOT_H = 34;
int memPage = 0;
int memAction = 0;                            // 0 recall, 1 store, 2 rename, 3 delete
int memEditIdx = -1;



const char* bandName(uint32_t hz) {
  for (int i = 0; i < NBANDS; i++) if (hz >= BANDS[i].lo && hz <= BANDS[i].hi) return BANDS[i].name;
  return nullptr;
}

String khzText(uint32_t hz) {                // 14074000 -> "14074.0" (kHz)
  char b[16];
  snprintf(b, sizeof b, "%lu.%lu", (unsigned long)(hz / 1000), (unsigned long)(hz % 1000 / 100));
  return String(b);
}

Rect memCell(int i) {
  int cols = L.portrait ? 2 : 4, rows = L.portrait ? 6 : 3;
  int top = TITLE_H + 4, bot = L.H - MEM_BOT_H - 4;
  int cw = (L.W - 4) / cols, ch = (bot - top) / rows;
  Rect r = {(int16_t)(2 + (i % cols) * cw + 1), (int16_t)(top + (i / cols) * ch + 1), (int16_t)(cw - 2), (int16_t)(ch - 2)};
  return r;
}

Rect memBtn(int k) {                          // STORE, RENAME, DELETE, page
  int w = (L.W - 10) / 4;
  Rect r = {(int16_t)(2 + k * (w + 2)), (int16_t)(L.H - MEM_BOT_H), (int16_t)w, (int16_t)(MEM_BOT_H - 2)};
  return r;
}

void drawMem() {
  tft.fillScreen(C_BG);
  static const char* HINT[4] = {"tap a memory to tune it", "tap a slot to store %s", "tap a memory to rename it",
                                "tap a memory to delete it"};
  char hint[64];
  snprintf(hint, sizeof hint, HINT[memAction], (khzText(rig.freq) + " " + curMode()).c_str());
  drawTitleBar("Memories", "Close", nullptr);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(memAction ? C_AMBER : C_DIM, C_PANEL);
  tft.drawString(fitText(hint, L.W - 150, 1), L.W / 2, 27, 1);
  for (int i = 0; i < MEM_PER_PAGE; i++) {
    int idx = memPage * MEM_PER_PAGE + i;
    const MemChan& m = mem[idx];
    Rect r = memCell(i);
    bool cur = m.hz && m.hz == rig.freq;
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 6, m.hz ? C_PANEL : C_BG);
    uint16_t edge = memAction == 1 ? C_AMBER : (memAction == 3 && m.hz ? C_RED : (cur ? C_GREEN : C_EDGE));
    tft.drawRoundRect(r.x, r.y, r.w, r.h, 6, edge);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(C_DIM, m.hz ? C_PANEL : C_BG);
    tft.drawString(String(idx + 1), r.x + 4, r.y + 3, 1);
    tft.setTextDatum(MC_DATUM);
    if (!m.hz) {
      tft.setTextColor(C_EDGE, C_BG);
      tft.drawString("empty", r.x + r.w / 2, r.y + r.h / 2, 1);
      continue;
    }
    tft.setTextColor(C_TEXT, C_PANEL);
    tft.drawString(fitText(m.name, r.w - 8, 2), r.x + r.w / 2, r.y + r.h / 2 - 7, 2);
    tft.setTextColor(C_ACCENT, C_PANEL);
    tft.drawString(fitText(khzText(m.hz) + " " + m.mode, r.w - 6, 1), r.x + r.w / 2, r.y + r.h / 2 + 10, 1);
  }
  static const char* BL[3] = {"STORE", "RENAME", "DELETE"};
  for (int k = 0; k < 4; k++) {
    Rect b = memBtn(k);
    bool on = k < 3 && memAction == k + 1;
    uint16_t col = k == 2 ? C_RED : C_ACCENT;
    tft.fillRoundRect(b.x, b.y, b.w, b.h, 5, on ? col : C_PANEL);
    tft.drawRoundRect(b.x, b.y, b.w, b.h, 5, col);
    tft.setTextColor(on ? C_BG : col, on ? col : C_PANEL);
    char t[12];
    if (k < 3) snprintf(t, sizeof t, "%s", BL[k]);
    else snprintf(t, sizeof t, "PAGE %d/2", memPage + 1);
    tft.drawString(t, b.x + b.w / 2, b.y + b.h / 2, b.w >= 70 ? 2 : 1);
  }
}

void showMem() {
  screen = SCR_MEM;
  panelCtl = -1;
  drawMem();
}

void onMemPress(int x, int y) {
  if (y < TITLE_H) { if (x < 72) { memAction = 0; showMain(); } return; }
  for (int k = 0; k < 4; k++) {
    if (!inRect(x, y, memBtn(k))) continue;
    if (k == 3) memPage ^= 1;
    else memAction = memAction == k + 1 ? 0 : k + 1;
    drawMem();
    return;
  }
  for (int i = 0; i < MEM_PER_PAGE; i++) {
    if (!inRect(x, y, memCell(i))) continue;
    int idx = memPage * MEM_PER_PAGE + i;
    MemChan& m = mem[idx];
    switch (memAction) {
      case 0:                                  // recall
        if (!m.hz || locked) return;
        setFreq(m.hz);
        if (m.mode[0] && strcmp(m.mode, curMode())) setMode(m.mode);
        showMain();
        return;
      case 1: {                                // store the current frequency and mode
        if (!rig.freq) return;
        m.hz = rig.freq;
        strncpy(m.mode, curMode(), sizeof m.mode - 1);
        m.mode[sizeof m.mode - 1] = 0;
        const char* b = bandName(m.hz);
        char def[14];
        snprintf(def, sizeof def, "%s %s", b ? b : "", m.mode);
        strncpy(m.name, b ? def : khzText(m.hz).c_str(), sizeof m.name - 1);
        m.name[sizeof m.name - 1] = 0;
        saveMems();
        memAction = 0;
        memEditIdx = idx;
        showKeyboard(KT_MEMNAME, "Name for memory " + String(idx + 1) + " (up to 13 characters)", m.name);
        return;
      }
      case 2:
        if (!m.hz) return;
        memEditIdx = idx;
        showKeyboard(KT_MEMNAME, "Name for memory " + String(idx + 1) + " (up to 13 characters)", m.name);
        return;
      case 3:
        if (!m.hz) return;
        m.hz = 0;
        m.name[0] = m.mode[0] = 0;
        saveMems();
        drawMem();
        return;
    }
  }
}
