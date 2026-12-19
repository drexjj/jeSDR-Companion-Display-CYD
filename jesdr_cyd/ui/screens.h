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
    default:          showMain(); break;
  }
}

void ctlTap(int id) {
  if (id < 0 || !ctlSupported(id)) return;
  Ctl& c = CTL[id];
  char cmd[48];
  switch (c.kind) {
    case K_LEVEL: case K_OFFSET: case K_CONSOLE:
      if (panelCtl == id) closePanel(); else openPanel(id);
      return;
    case K_FUNC:
      c.on = !c.on; c.known = true;
      snprintf(cmd, sizeof cmd, "U %s %d", c.name, c.on ? 1 : 0);
      rigSet(cmd);
      break;
    case K_TCIFUNC:
      c.on = !c.on; c.known = true;
      snprintf(cmd, sizeof cmd, "%s:0,%s;", c.name, c.on ? "true" : "false");
      tciQueue(cmd);
      break;
    case K_AGC: {
      const int seq[] = {2, 5, 3, 0};             // FAST, MED, SLOW, OFF
      int i = 0;
      while (i < 4 && seq[i] != (int)c.value) i++;
      c.value = seq[(i + 1) % 4];
      c.known = true;
      snprintf(cmd, sizeof cmd, "L AGC %d", (int)c.value);
      rigSet(cmd);
      break;
    }
    case K_FILTER: {
      const int* p; int n;
      filterPresets(p, n);
      int i = 0;
      while (i < n && p[i] <= rig.passband) i++;
      rig.passband = p[i % n];
      snprintf(cmd, sizeof cmd, "M %s %d", rig.mode, rig.passband);
      rigSet(cmd);
      break;
    }
    case K_SPLIT:
      c.on = !c.on; c.known = true;
      rigSet(c.on ? "S 1 VFOB" : "S 0 VFOA");
      if (!c.on) { splitTxHz = 0; splitFromSpot = false; }
      break;
    case K_LOCAL:                                   // CW decoder on / off
      cwOn = !cwOn;
      updateIqWanted();
      scopeReset = true;
      break;
    case K_ACTION:                                  // FT8 decode list / macros / map / zero-beat
      if (id == C_MACRO) showMacros();
      else if (id == C_HEARD) showHeard();
      else if (id == C_MEM) showMem();
      else if (id == C_SPOTS) showSpotList();
      else if (id == C_ZERO) { zeroBeat(); dCtl = true; }
      else showDecodes();
      return;
  }
  dCtl = dSub = true;
  if (wfMode()) scopeRepaint = true;
}
