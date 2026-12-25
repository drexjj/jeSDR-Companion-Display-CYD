// Which screen is showing: redraw it, and the control tiles that open screens (part of the firmware build unit: included by main.cpp, in order)
#pragma once

void redrawCurrentScreen() {
  switch (screen) {
    case SCR_SETUP:   showSetup(); break;
    case SCR_DECODES: showDecodes(); break;
    case SCR_MACROS:  showMacros(); break;
    case SCR_HEARD:   showHeard(); break;
    case SCR_MEM:     showMem(); break;
    case SCR_SPOTS:   showSpotList(); break;
    case SCR_COND:    showCond(); break;
    case SCR_POWER:   showPower(); break;
    case SCR_LOG:     screen = SCR_LOG; drawLogForm(); break;
    case SCR_LOGL:    showLogList(); break;
    default:          showMain(); break;
  }
}

void ctlTap(int id) {
  if (id < 0 || !ctlSupported(id)) return;
  Ctl& c = CTL[id];
  switch (c.kind) {
    case K_LEVEL: case K_OFFSET: case K_CONSOLE:
      if (panelCtl == id) closePanel(); else openPanel(id);
      return;
    case K_ACTION:                                  // FT8 decode list / macros / map / zero-beat
      if (id == C_MACRO) showMacros();
      else if (id == C_HEARD) showHeard();
      else if (id == C_MEM) showMem();
      else if (id == C_SPOTS) showSpotList();
      else if (id == C_LOG) showLogForm(dxCall.c_str());
      else if (id == C_ZERO) { zeroBeat(); dCtl = true; }
      else showDecodes();
      return;
    default:
      ctlToggle(id);
  }
  if (wfMode()) scopeRepaint = true;
}
