// Memory channels: storage (part of the firmware build unit: included by main.cpp, in order)
#pragma once

const int MEM_N = 24;
MemChan mem[MEM_N];

void loadMems() {
  prefs.begin("jesdr", true);
  size_t n = prefs.getBytes("mem", mem, sizeof mem);
  prefs.end();
  if (n != sizeof mem) memset(mem, 0, sizeof mem);
  for (auto& m : mem) { m.mode[sizeof m.mode - 1] = 0; m.name[sizeof m.name - 1] = 0; }
}

void saveMems() {
  prefs.begin("jesdr", false);
  prefs.putBytes("mem", mem, sizeof mem);
  prefs.end();
}
