// M5Stack Tab5 screen: the operator control tiles (the shared core's control pages: VOL,
// IF GAIN, AGC, FILTER, NR, NB, SPLIT, RIT ...) and the adjust panel for the levels, which
// opens over the spectrum. (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once

namespace t5 {
const int TILE_Y = BODY_Y + BODY_H, TILE_W = (W - 6 * 12) / 5;
// FT8 / FT4 / FT2 have no bottom button row (tuning, span and the rest aren't used there): the
// tiles move down into its place and the FTx screen gets their room
bool ftxLayout() { return isFtxMode() && digiLayout(); }
int tileY() { return ftxLayout() ? H - TILE_H : TILE_Y; }

int tileX(int i) { return 12 + i * (TILE_W + 12); }

void drawTile(int i, const char* cap, const char* val, uint16_t edge, uint16_t fill, uint16_t valCol) {
  int x = tileX(i), y = tileY() + 6, h = TILE_H - 12;
  tft.fillRoundRect(x, y, TILE_W, h, 12, fill);
  tft.drawRoundRect(x, y, TILE_W, h, 12, edge);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(top_center);
  tft.setTextColor(DIM, fill);
  tft.drawString(cap, x + TILE_W / 2, y + 6);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextDatum(middle_center);
  tft.setTextColor(valCol, fill);
  tft.drawString(val, x + TILE_W / 2, y + h / 2 + 12);
}

void drawTiles() {
  tft.fillRect(0, tileY(), W, TILE_H, BG);
  const ::Page& pg = curPage();
  for (int i = 0; i < 4; i++) {
    int id = pageCtl(pg, i);
    if (id < 0) { int x = tileX(i); tft.drawRoundRect(x, tileY() + 6, TILE_W, TILE_H - 12, 12, EDGE); continue; }
    bool sup = ctlSupported(id), act = ctlActive(id), sel = panelCtl == id;
    CtlKind k = CTL[id].kind;
    uint16_t on = (k == K_FUNC || k == K_TCIFUNC || k == K_LOCAL || k == K_ACTION || k == K_CYCLE || k == K_CONFLAG) ? GREEN : AMBER;
    drawTile(i, CTL[id].label, ctlValue(id, false).c_str(), sel ? ACCENT : (act ? on : EDGE),
             sel ? EDGE : PANEL, !sup ? EDGE : (act ? on : TEXT));
  }
  drawTile(4, "PAGE", pg.name, ACCENT, PANEL, ACCENT);
  int np = nPages(), x = tileX(4) + TILE_W / 2 - (np - 1) * 9;   // one dot per page
  for (int p = 0; p < np; p++)
    tft.fillCircle(x + p * 18, tileY() + TILE_H - 22, 5, p == pageIdx % np ? ACCENT : EDGE);
}

// ---- the adjust panel (over the spectrum and waterfall) ----
const int PN_X = 40, PN_W = W - 80;
struct R { int x, y, w, h; };
R pnMinus() { return {PN_X + 20, SC_Y + 110, 160, 120}; }
R pnPlus()  { return {PN_X + PN_W - 180, SC_Y + 110, 160, 120}; }
R pnBar()   { return {PN_X + 220, SC_Y + 140, PN_W - 440, 60}; }
R pnClose() { return {PN_X + PN_W - 200, SC_Y + 20, 180, 70}; }
R pnOff()   { return {W / 2 - 90, SC_Y + SC_H - 100, 180, 70}; }   // RIT / XIT: off and back to 0
bool inR(const R& r, int x, int y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

float ctlFraction(int id) {
  const Ctl& c = CTL[id];
  float mn, mx, step;
  levelRange(c, mn, mx, step);
  if (c.kind == K_OFFSET) return (c.offset - c.minV) / (c.maxV - c.minV);
  return mx > mn ? (c.value - mn) / (mx - mn) : 0;
}

void drawPanel() {
  int id = panelCtl;
  if (id < 0) return;
  tft.startWrite();
  tft.fillRect(0, SC_Y, W, SC_H, BG);
  tft.fillRoundRect(PN_X, SC_Y + 8, PN_W, SC_H - 16, 16, PANEL);
  tft.drawRoundRect(PN_X, SC_Y + 8, PN_W, SC_H - 16, 16, ACCENT);
  tft.setFont(&fonts::FreeSansBold24pt7b);
  tft.setTextDatum(middle_left);
  tft.setTextColor(TEXT, PANEL);
  tft.drawString(CTL[id].label, PN_X + 30, SC_Y + 55);
  tft.setTextDatum(middle_center);
  tft.drawString(ctlValue(id, true).c_str(), W / 2, SC_Y + 55);
  R c = pnClose();
  tft.drawRoundRect(c.x, c.y, c.w, c.h, 12, ACCENT);
  tft.setFont(&fonts::FreeSansBold18pt7b);
  tft.setTextColor(ACCENT, PANEL);
  tft.drawString("Close", c.x + c.w / 2, c.y + c.h / 2);
  R m = pnMinus(), p = pnPlus(), b = pnBar();
  for (int k = 0; k < 2; k++) {
    const R& r = k ? p : m;
    tft.fillRoundRect(r.x, r.y, r.w, r.h, 14, EDGE);
    tft.setFont(&fonts::FreeSansBold24pt7b);
    tft.setTextSize(2);
    tft.setTextColor(TEXT, EDGE);
    tft.drawString(k ? "+" : "-", r.x + r.w / 2, r.y + r.h / 2);
    tft.setTextSize(1);
  }
  float f = constrain(ctlFraction(id), 0.0f, 1.0f);
  tft.fillRoundRect(b.x, b.y, b.w, b.h, 10, BG);
  tft.fillRoundRect(b.x, b.y, (int)(b.w * f), b.h, 10, AMBER);
  tft.drawRoundRect(b.x, b.y, b.w, b.h, 10, EDGE);
  tft.setFont(&fonts::FreeSans12pt7b);
  tft.setTextDatum(top_center);
  tft.setTextColor(DIM, PANEL);
  tft.drawString("tap or drag the bar, or use - and +", W / 2, b.y + b.h + 16);
  if (CTL[id].kind == K_OFFSET) {
    R o = pnOff();
    tft.setTextDatum(middle_center);
    tft.drawRoundRect(o.x, o.y, o.w, o.h, 12, ACCENT);
    tft.setFont(&fonts::FreeSansBold18pt7b);
    tft.setTextColor(ACCENT, PANEL);
    tft.drawString("Off", o.x + o.w / 2, o.y + o.h / 2);
  }
  tft.endWrite();
  dPanel = false;
}

// true when the panel took the touch (down: first contact; else a drag)
bool panelTouch(int x, int y, bool down) {
  int id = panelCtl;
  if (id < 0 || y < SC_Y || y >= SC_Y + SC_H) return false;   // the panel's whole area
  panelTouched = millis();
  R b = pnBar();
  if (down) {
    if (inR(pnClose(), x, y)) { closePanel(); scopeRedraw = true; drawTiles(); return true; }
    if (inR(pnMinus(), x, y)) { ctlStep(id, -1); return true; }
    if (inR(pnPlus(), x, y))  { ctlStep(id, +1); return true; }
    if (CTL[id].kind == K_OFFSET && inR(pnOff(), x, y)) {
      CTL[id].offset = 0; CTL[id].on = false; CTL[id].known = true;
      ctlSendOffset(id);
      dCtl = dSub = dPanel = true;
      return true;
    }
  }
  if (x >= b.x - 20 && x < b.x + b.w + 20 && y >= b.y - 30 && y < b.y + b.h + 30) {
    ctlSetFraction(id, (float)(x - b.x) / b.w);
    dPanel = dCtl = true;
  }
  return true;
}

void showNote(const char* s) { strncpy(t5Note, s, sizeof t5Note - 1); t5NoteAt = millis(); scopeRedraw = true; }

// a tap on the tile row; true when it was there
bool tilesPress(int x, int y) {
  if (y < tileY() || y >= tileY() + TILE_H) return false;
  int i = (x - 12) / (TILE_W + 12);
  if (i < 0 || i > 4) return true;
  if (i == 4) { closePanel(); scopeRedraw = true; pageIdx = (pageIdx + 1) % nPages(); drawTiles(); return true; }
  int id = pageCtl(curPage(), i);
  if (id < 0 || !ctlSupported(id)) return true;
  switch (CTL[id].kind) {
    case K_LEVEL: case K_OFFSET: case K_CONSOLE:
      if (panelCtl == id) { closePanel(); scopeRedraw = true; } else openPanel(id);
      break;
    case K_ACTION:
      if (id == C_ZERO) zeroBeat();
      else if (id == C_MACRO) { drawMacrosT5(); return true; }
      else if (id == C_MEM) { drawMemT5(); return true; }
      else if (id == C_SPOTS) { drawSpotsT5(); return true; }
      else if (id == C_HEARD) { drawHeardT5(); return true; }
      else if (id == C_LOG) { closePanel(); showLogForm(dxCall.c_str()); return true; }
      else if (id == C_COND) { closePanel(); if (S.solar && !solar.ok) solarWant = true; drawCondT5(); return true; }
      else if (id == C_AB) abSwap();
      else if (id == C_TUNE) hp::setTune(!hp::tuneOn);
      else if (id == C_REC) { closePanel(); drawRecT5(); return true; }
      else { drawDecodesT5(); return true; }
      break;
    default:
      ctlToggle(id);
  }
  drawTiles();
  return true;
}
}  // namespace t5
