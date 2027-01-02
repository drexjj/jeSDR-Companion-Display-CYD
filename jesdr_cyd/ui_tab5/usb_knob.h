// M5Stack Tab5: a USB volume knob (AIMOS AM-U001 and the like) on the USB-A port. These knobs
// are HID "consumer control" devices: each click of the knob sends Volume Up or Volume Down, and
// a press sends Mute, like the media keys on a keyboard. The knob then works the VOL tile: the
// Tab5's speaker with radio audio on, otherwise the radio's own volume. Here the knob works like
// the CYD's tuning knob: turning tunes, or adjusts the control whose panel is open; a press steps
// the tuning step, a hold (when the knob reports it) locks the VFO.
//
// The USB-A socket is on the ESP32-P4's high-speed USB controller (the USB Host Library's
// default) and its 5 V is switched by an IO expander. Report layouts differ from knob to knob,
// so the HID report descriptor is read and parsed; a few keyboards' volume keys work too.
// A USB keyboard types into the text boxes and has shortcuts for the radio (app.h, keyboardPoll()).
// (part of the firmware build unit: included by ui_tab5/app.h)
#pragma once
#include "usb/usb_host.h"
#include "hal/usb_dwc_ll.h"                   // the controller's registers: full speed only

namespace uk {

// ---- HID report descriptor: where the consumer-page and keyboard-page inputs are ----
struct Field {
  uint8_t rid;                  // report ID (0 = the device uses none)
  uint16_t bit;                 // first bit, after the report ID byte
  uint8_t size, count;          // bits per element, elements
  bool var;                     // a bit per usage (variable) or an array of usage codes
  uint16_t page;
  int32_t lmin;
  uint16_t umin, umax;          // usage range, when no usage list
  uint8_t nus;
  uint16_t us[16];              // usage list
};
const int MAXF = 16;

static uint32_t itemVal(const uint8_t* p, int sz) {
  uint32_t v = 0;
  for (int i = 0; i < sz; i++) v |= (uint32_t)p[i] << (8 * i);
  return v;
}
static int32_t itemSigned(const uint8_t* p, int sz) {
  uint32_t v = itemVal(p, sz);
  if (sz == 1) return (int8_t)v;
  if (sz == 2) return (int16_t)v;
  return (int32_t)v;
}

// Fills out[] with the input fields on the consumer (0x0C), keyboard (0x07), generic desktop
// (0x01: a mouse's X, Y and wheel) and button (0x09) pages. Returns how many; *ids is set when the
// device numbers its reports.
int parseReportDesc(const uint8_t* d, int n, Field* out, int maxf, bool* ids) {
  struct G { uint16_t page; int32_t lmin; uint8_t size, count, rid; } g = {0, 0, 0, 0, 0}, stack[4];
  int sp = 0;
  uint16_t us[16]; int nus = 0; uint16_t umin = 0, umax = 0; bool range = false;
  struct { uint8_t rid; uint16_t bits; } pos[8];
  int npos = 0, nf = 0;
  *ids = false;
  for (int i = 0; i < n;) {
    uint8_t b = d[i];
    if (b == 0xFE) { if (i + 1 >= n) break; i += 3 + d[i + 1]; continue; }   // long item
    int sz = (b & 3) == 3 ? 4 : (b & 3);
    if (i + 1 + sz > n) break;
    const uint8_t* p = d + i + 1;
    int type = (b >> 2) & 3, tag = b >> 4;
    if (type == 1) {                              // global
      switch (tag) {
        case 0: g.page = (uint16_t)itemVal(p, sz); break;
        case 1: g.lmin = itemSigned(p, sz); break;
        case 7: g.size = (uint8_t)itemVal(p, sz); break;
        case 8: g.rid = (uint8_t)itemVal(p, sz); *ids = true; break;
        case 9: g.count = (uint8_t)itemVal(p, sz); break;
        case 10: if (sp < 4) stack[sp++] = g; break;
        case 11: if (sp > 0) g = stack[--sp]; break;
      }
    } else if (type == 2) {                       // local
      uint32_t v = itemVal(p, sz);
      if (sz == 4 && tag <= 2 && (v >> 16)) g.page = (uint16_t)(v >> 16);   // extended usage
      if (tag == 0 && nus < 16) us[nus++] = (uint16_t)v;
      else if (tag == 1) { umin = (uint16_t)v; range = true; }
      else if (tag == 2) { umax = (uint16_t)v; range = true; }
    } else if (type == 0) {                       // main
      if (tag == 8) {                             // Input
        int k = 0;
        while (k < npos && pos[k].rid != g.rid) k++;
        if (k == npos && npos < 8) { pos[npos].rid = g.rid; pos[npos].bits = 0; npos++; }
        if (k < 8) {
          bool constant = itemVal(p, sz) & 1;
          bool want = g.page == 0x0C || g.page == 0x07 || g.page == 0x01 || g.page == 0x09;
          if (!constant && want && nf < maxf && g.size && g.count) {
            Field& f = out[nf++];
            f.rid = g.rid; f.bit = pos[k].bits; f.size = g.size; f.count = g.count;
            f.var = itemVal(p, sz) & 2;
            f.page = g.page; f.lmin = g.lmin;
            f.umin = range ? umin : 0; f.umax = range ? umax : 0;
            f.nus = range ? 0 : nus;
            memcpy(f.us, us, sizeof us);
          }
          pos[k].bits += g.size * g.count;
        }
      }
      nus = 0; range = false; umin = umax = 0;    // locals end with every main item
    }
    i += 1 + sz;
  }
  return nf;
}

static uint32_t getBits(const uint8_t* d, int n, int bit, int size) {
  uint32_t v = 0;
  for (int i = 0; i < size && i < 32; i++) {
    int b = bit + i;
    if (b / 8 >= n) break;
    if (d[b / 8] & (1 << (b % 8))) v |= 1u << i;
  }
  return v;
}

// The usages held down in one report: (page << 16) | usage.
int activeUsages(const Field* fs, int nf, bool ids, const uint8_t* d, int n, uint8_t* ridOut, uint32_t* act, int maxa) {
  uint8_t rid = 0;
  if (ids) { if (n < 1) return 0; rid = d[0]; d++; n--; }
  *ridOut = rid;
  int na = 0;
  for (int i = 0; i < nf; i++) {
    const Field& f = fs[i];
    if (f.rid != rid) continue;
    for (int k = 0; k < f.count && na < maxa; k++) {
      uint32_t v = getBits(d, n, f.bit + k * f.size, f.size);
      uint16_t u = 0;
      if (f.var) {
        if (!v) continue;
        u = f.nus ? f.us[k < f.nus ? k : f.nus - 1] : (uint16_t)(f.umin + k);
      } else {
        int idx = (int)v - f.lmin;
        if (idx < 0) continue;
        u = f.nus ? (idx < f.nus ? f.us[idx] : 0) : (uint16_t)(f.umin + idx);
      }
      if (u) act[na++] = ((uint32_t)f.page << 16) | u;
    }
  }
  return na;
}

// A mouse report: X, Y and wheel movement (relative) and the buttons, from the generic desktop and
// button fields. False when the report has none of them.
bool mouseReport(const Field* fs, int nf, bool ids, const uint8_t* d, int n, int* dx, int* dy, int* wheel, uint8_t* btn) {
  uint8_t rid = 0;
  if (ids) { if (n < 1) return false; rid = d[0]; d++; n--; }
  bool any = false;
  *dx = *dy = *wheel = 0; *btn = 0;
  for (int i = 0; i < nf; i++) {
    const Field& f = fs[i];
    if (f.rid != rid || !f.var) continue;
    for (int k = 0; k < f.count; k++) {
      uint16_t u = f.nus ? f.us[k < f.nus ? k : f.nus - 1] : (uint16_t)(f.umin + k);
      uint32_t raw = getBits(d, n, f.bit + k * f.size, f.size);
      int32_t v = (int32_t)raw;
      if (f.lmin < 0 && f.size < 32 && (raw & (1u << (f.size - 1)))) v -= (int32_t)(1u << f.size);   // signed
      if (f.page == 0x01) {
        if (u == 0x30) { *dx += v; any = true; }
        else if (u == 0x31) { *dy += v; any = true; }
        else if (u == 0x38) { *wheel += v; any = true; }
      } else if (f.page == 0x09 && u >= 1 && u <= 8) {
        if (v) *btn |= 1 << (u - 1);
        any = true;
      }
    }
  }
  return any;
}

bool hasMouse(const Field* fs, int nf) {
  for (int i = 0; i < nf; i++) {
    const Field& f = fs[i];
    if (f.page != 0x01) continue;
    if (f.nus) { for (int u = 0; u < f.nus; u++) if (f.us[u] == 0x30) return true; }
    else if (f.umin <= 0x30 && f.umax >= 0x30) return true;
  }
  return false;
}

// what a usage does here: +1 volume up, -1 volume down, 2 mute
int usageAction(uint32_t u) {
  switch (u) {
    case 0x000C00E9: case 0x00070080:     return 1;    // consumer Volume Increment; keyboard Volume Up
    case 0x000C00EA: case 0x00070081:     return -1;   // consumer Volume Decrement; keyboard Volume Down
    case 0x000C00E2: case 0x0007007F:     return 2;    // consumer Mute; keyboard Mute
  }
  return 0;
}

// ---- the knob's events, for the UI loop ----
volatile int steps = 0;         // knob clicks: + clockwise (volume up), - counterclockwise
volatile int presses = 0;       // short presses of the knob (its Mute key)
volatile bool btnDown = false;  // the knob is held down now (for a knob that reports the release)
volatile uint32_t btnDownAt = 0;
// a mouse: movement and wheel add up until the UI loop takes them; the buttons as they are now
volatile int mouseDx = 0, mouseDy = 0, mouseWheel = 0;
volatile uint8_t mouseBtn = 0;
volatile bool mousePresent = false;
volatile uint32_t mouseAt = 0;                  // when it last moved or clicked
volatile bool present = false;  // a knob (or keyboard with volume keys) is plugged in
// a keyboard: key presses (usage | KM_* bits) in a ring, and the key held down now (for repeat)
const uint16_t KM_SHIFT = 0x100, KM_CTRL = 0x200, KM_ALT = 0x400;
volatile uint16_t keyQ[32];
volatile uint8_t keyHead = 0, keyTail = 0;
volatile uint16_t keyHeld = 0;
volatile uint32_t keyHeldAt = 0;
volatile bool kbdPresent = false;
// for the status line: 0 nothing plugged in, 1 a knob with volume keys, 2 a USB device without
// volume keys in its descriptor (still watched), 3 the USB host could not start, 4 something is
// plugged in (the port sees it) but it has not started up: retrying, 5 a mouse, 6 a keyboard,
// 7 a keyboard and mouse
volatile uint8_t state = 0;
char devName[24] = "";          // "2341:8036", for the log and SETUP

// ---- USB host ----
struct Iface {
  uint8_t num, ep;
  uint16_t mps;
  usb_transfer_t* x;
  volatile bool busy;
  Field f[MAXF];
  int nf;
  bool ids;
  bool mouse;                   // this interface is a mouse
  bool kbd;                     // this interface has a keyboard's letter keys
  bool descOk;                  // its report descriptor was read
  uint8_t proto;                // boot protocol: 1 keyboard, 2 mouse
  uint16_t rdLen;
  uint8_t prevRid[4];
  uint32_t prev[4][16];
  int nprev[4];
  uint8_t raw[16];              // no usable descriptor: the last report, for the fallback
};
usb_host_client_handle_t client = nullptr;
usb_device_handle_t dev = nullptr;
Iface ifs[4];
int nif = 0;
volatile uint8_t newAddr = 0;
volatile bool gone = false;
volatile bool ctrlDone = false;

void clientEvent(const usb_host_client_event_msg_t* m, void*) {
  if (m->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
    Serial.printf("[usb] a device was plugged in (address %d)\n", m->new_dev.address);
    if (!dev) newAddr = m->new_dev.address;
  }
  else if (m->event == USB_HOST_CLIENT_EVENT_DEV_GONE) { if (m->dev_gone.dev_hdl == dev) gone = true; }
}

// does this interface's descriptor have volume up, down or mute anywhere?
bool hasVolumeKeys(const Iface& f) {
  for (int k = 0; k < f.nf; k++) {
    const Field& x = f.f[k];
    if (x.nus) { for (int u = 0; u < x.nus; u++) if (usageAction(((uint32_t)x.page << 16) | x.us[u])) return true; }
    else for (uint32_t v = x.umin; v <= x.umax && v < 0x400; v++) if (usageAction(((uint32_t)x.page << 16) | v)) return true;
  }
  return false;
}

void ctrlCb(usb_transfer_t*) { ctrlDone = true; }

// a control transfer, waited for here (the callbacks run inside handle_events)
bool control(usb_transfer_t* x, uint8_t reqType, uint8_t req, uint16_t value, uint16_t index, uint16_t len) {
  usb_setup_packet_t* s = (usb_setup_packet_t*)x->data_buffer;
  s->bmRequestType = reqType; s->bRequest = req; s->wValue = value; s->wIndex = index; s->wLength = len;
  x->num_bytes = sizeof(usb_setup_packet_t) + len;
  x->device_handle = dev;
  x->bEndpointAddress = 0;
  x->callback = ctrlCb;
  x->context = nullptr;
  ctrlDone = false;
  if (usb_host_transfer_submit_control(client, x) != ESP_OK) return false;
  uint32_t t0 = millis();
  while (!ctrlDone && millis() - t0 < 1000) usb_host_client_handle_events(client, pdMS_TO_TICKS(10));
  return ctrlDone && x->status == USB_TRANSFER_STATUS_COMPLETED;
}

void act(int a) {
  if (a == 1) steps++;
  else if (a == -1) steps--;
  else if (a == 2) { btnDown = true; btnDownAt = millis(); }
}
void release(int a) {                             // the key let go: a press, unless it became a hold
  if (a == 2 && btnDown) { btnDown = false; presses++; }
}

// a keyboard key went down: into the ring, with Shift, Ctrl and Alt as they are in this report
void keyDown(uint32_t u, const uint32_t* now, int na) {
  if ((u >> 16) != 0x07) return;
  uint16_t k = u & 0xFFFF;
  if (k < 0x04 || k > 0xA4 || (k >= 0x7F && k <= 0x81)) return;   // not a key; the volume keys are the knob's
  uint16_t m = 0;
  for (int i = 0; i < na; i++) {
    uint32_t v = now[i];
    if (v == 0x000700E1 || v == 0x000700E5) m |= KM_SHIFT;
    if (v == 0x000700E0 || v == 0x000700E4) m |= KM_CTRL;
    if (v == 0x000700E2 || v == 0x000700E6) m |= KM_ALT;
  }
  uint8_t nx = (keyHead + 1) % 32;
  if (nx != keyTail) { keyQ[keyHead] = k | m; keyHead = nx; }
  keyHeld = k | m;
  keyHeldAt = millis();
}

bool hasKeyboard(const Field* fs, int nf) {     // the letter keys (usage 0x04, A) are there
  for (int i = 0; i < nf; i++) {
    const Field& f = fs[i];
    if (f.page != 0x07) continue;
    if (f.nus) { for (int u = 0; u < f.nus; u++) if (f.us[u] == 0x04) return true; }
    else if (f.umin <= 0x04 && f.umax >= 0x04) return true;
  }
  return false;
}

void onReport(Iface& f, const uint8_t* d, int n) {
  if (f.mouse) {
    int dx, dy, wh; uint8_t b;
    bool got;
    if (f.nf) got = mouseReport(f.f, f.nf, f.ids, d, n, &dx, &dy, &wh, &b);
    else if (n >= 3) { b = d[0]; dx = (int8_t)d[1]; dy = (int8_t)d[2]; wh = n >= 4 ? (int8_t)d[3] : 0; got = true; }   // boot mouse
    else got = false;
    if (got) {
      mouseDx += dx; mouseDy += dy; mouseWheel += wh;
      if (dx || dy || wh || b != mouseBtn) mouseAt = millis();
      mouseBtn = b;
      return;
    }
  }
  if (!f.nf && f.descOk) return;                  // a vendor interface (Logitech's own): nothing for us
  if (!f.nf) {                                    // no descriptor: look for the codes themselves
    bool changed = memcmp(f.raw, d, n < 16 ? n : 16) != 0;
    memset(f.raw, 0, sizeof f.raw);
    memcpy(f.raw, d, n < 16 ? n : 16);
    if (!changed) return;
    for (int i = 0; i + 1 < n; i++)
      if (d[i + 1] == 0 && (d[i] == 0xE9 || d[i] == 0xEA || d[i] == 0xE2)) {
        int a = usageAction(0x000C0000 | d[i]);
        act(a);
        release(a);
        return;
      }
    return;
  }
  uint32_t now[16];
  uint8_t rid;
  int na = activeUsages(f.f, f.nf, f.ids, d, n, &rid, now, 16);
  int slot = 0;
  while (slot < 4 && f.prevRid[slot] != rid && f.nprev[slot] >= 0) slot++;
  if (slot == 4) slot = 0;
  if (f.nprev[slot] < 0) { f.prevRid[slot] = rid; f.nprev[slot] = 0; }
  for (int i = 0; i < na; i++) {                  // newly pressed
    bool was = false;
    for (int j = 0; j < f.nprev[slot]; j++) if (f.prev[slot][j] == now[i]) was = true;
    if (!was) { act(usageAction(now[i])); if (f.kbd) keyDown(now[i], now, na); }
  }
  for (int j = 0; j < f.nprev[slot]; j++) {      // let go
    bool still = false;
    for (int i = 0; i < na; i++) if (now[i] == f.prev[slot][j]) still = true;
    if (!still) {
      release(usageAction(f.prev[slot][j]));
      if (f.kbd && (f.prev[slot][j] & 0xFF) == (keyHeld & 0xFF) && (f.prev[slot][j] >> 16) == 0x07) keyHeld = 0;
    }
  }
  memcpy(f.prev[slot], now, sizeof now);
  f.nprev[slot] = na;
}

void inCb(usb_transfer_t* x) {
  Iface& f = *(Iface*)x->context;
  if (x->status == USB_TRANSFER_STATUS_COMPLETED) onReport(f, x->data_buffer, x->actual_num_bytes);
  bool again = !gone && x->status != USB_TRANSFER_STATUS_NO_DEVICE && x->status != USB_TRANSFER_STATUS_CANCELED;
  if (again && usb_host_transfer_submit(x) == ESP_OK) return;
  f.busy = false;
}

}  // namespace uk
#include "usb_eth.h"                          // HL2 build: a USB Ethernet adapter for a cable to the radio
namespace uk {

void closeDevice() {
#if HPSDR_OK
  if (ue::dev) {                                  // the Ethernet adapter
    ue::close();
    if (dev) usb_host_device_close(client, dev);
    dev = nullptr; state = 0;
    return;
  }
#endif
  for (int i = 0; i < nif; i++) {
    Iface& f = ifs[i];
    if (f.busy) { usb_host_endpoint_halt(dev, f.ep); usb_host_endpoint_flush(dev, f.ep); }
    uint32_t t0 = millis();
    while (f.busy && millis() - t0 < 500) usb_host_client_handle_events(client, pdMS_TO_TICKS(10));
    usb_host_interface_release(client, dev, f.num);
    if (f.x) { usb_host_transfer_free(f.x); f.x = nullptr; }
  }
  nif = 0;
  if (dev) usb_host_device_close(client, dev);
  dev = nullptr;
  present = false;
  mousePresent = false;
  kbdPresent = false;
  keyHeld = 0;
  mouseBtn = 0;
  state = 0;
  Serial.println("[usb] knob unplugged");
}

void openDevice(uint8_t addr) {
  if (usb_host_device_open(client, addr, &dev) != ESP_OK) { dev = nullptr; return; }
  const usb_device_desc_t* dd = nullptr;
  usb_host_get_device_descriptor(dev, &dd);
  const usb_config_desc_t* cfg = nullptr;
  if (usb_host_get_active_config_descriptor(dev, &cfg) != ESP_OK || !cfg) { usb_host_device_close(client, dev); dev = nullptr; return; }
  // the HID interfaces and their interrupt IN endpoints
  const uint8_t* p = (const uint8_t*)cfg;
  int total = cfg->wTotalLength;
  Iface* cur = nullptr;
  nif = 0;
  for (int i = 0; i + 2 <= total;) {
    int len = p[i], type = p[i + 1];
    if (len < 2 || i + len > total) break;
    if (type == 4 && len >= 9) {                  // interface
      cur = nullptr;
      if (p[i + 5] == 3 && p[i + 3] == 0 && nif < 4) {   // HID, first alternate setting
        cur = &ifs[nif];
        memset(cur, 0, sizeof *cur);
        cur->num = p[i + 2];
        cur->proto = p[i + 7];
      }
    } else if (type == 0x21 && cur && len >= 9) { // HID descriptor: the report descriptor's length
      cur->rdLen = p[i + 7] | (p[i + 8] << 8);
    } else if (type == 5 && cur && !cur->ep && len >= 7 && (p[i + 2] & 0x80) && (p[i + 3] & 3) == 3) {
      cur->ep = p[i + 2];
      cur->mps = (p[i + 4] | (p[i + 5] << 8)) & 0x7FF;
      nif++;
      cur = nullptr;
    }
    i += len;
  }
#if HPSDR_OK
  if (!nif && dd) {                               // an Ethernet adapter?
    ue::Ecm e;
    if (ue::parse(p, total, e)) {
      if (ue::open(dev, e, dd->idVendor, dd->idProduct)) {
        snprintf(devName, sizeof devName, "%04x:%04x", dd->idVendor, dd->idProduct);
        state = 8;
        return;
      }
    } else if (dd->bNumConfigurations > 1) {      // CDC-ECM may be in another configuration (Realtek, WCH)
      usb_transfer_t* cx = nullptr;
      uint8_t c = 0;
      if (usb_host_transfer_alloc(1024 + sizeof(usb_setup_packet_t), 0, &cx) == ESP_OK) {
        c = ue::findEcmConfig(cx, dd->bNumConfigurations);
        usb_host_transfer_free(cx);
      }
      if (c && c != cfg->bConfigurationValue) {
        Serial.printf("[usb] %04x:%04x has Ethernet (CDC-ECM) in configuration %d: starting it again in that one\n",
                      dd->idVendor, dd->idProduct, c);
        ue::learn(dd->idVendor, dd->idProduct, c);
        usb_host_device_close(client, dev);
        dev = nullptr;
        state = 4;
        usb_host_lib_set_root_port_power(false);
        vTaskDelay(pdMS_TO_TICKS(400));
        usb_host_lib_set_root_port_power(true);
        return;
      }
    }
    if (e.ncm) Serial.printf("[usb] %04x:%04x is a CDC-NCM Ethernet adapter: not supported yet (CDC-ECM ones are)\n", dd->idVendor, dd->idProduct);
    else if (e.vendor && !e.ncm) Serial.printf("[usb] %04x:%04x: if this is an Ethernet adapter, it has no CDC-ECM mode (ASIX ones don't)\n", dd->idVendor, dd->idProduct);
  }
#endif
  if (!nif) {                                     // not a HID device: leave it alone
    Serial.printf("[usb] device %04x:%04x has no HID input\n", dd ? dd->idVendor : 0, dd ? dd->idProduct : 0);
    state = 2;
    usb_host_device_close(client, dev);
    dev = nullptr;
    return;
  }
  usb_transfer_t* cx = nullptr;
  usb_host_transfer_alloc(1024 + sizeof(usb_setup_packet_t), 0, &cx);
  int open = 0, usable = 0, mice = 0, kbds = 0;
  for (int i = 0; i < nif; i++) {
    Iface& f = ifs[i];
    if (usb_host_interface_claim(client, dev, f.num, 0) != ESP_OK) { f.ep = 0; continue; }
    if (cx) {
      control(cx, 0x21, 0x0A, 0, f.num, 0);       // SET_IDLE: report changes only
      uint16_t len = f.rdLen ? (f.rdLen < 1024 ? f.rdLen : 1024) : 256;
      if ((f.descOk = control(cx, 0x81, 0x06, 0x2200, f.num, len)))   // GET_DESCRIPTOR (report)
        f.nf = parseReportDesc(cx->data_buffer + sizeof(usb_setup_packet_t), cx->actual_num_bytes - sizeof(usb_setup_packet_t), f.f, MAXF, &f.ids);
    }
    for (int s = 0; s < 4; s++) f.nprev[s] = -1;
    f.mouse = f.nf ? hasMouse(f.f, f.nf) : f.proto == 2;
    if (f.mouse) mice++;
    f.kbd = f.nf && hasKeyboard(f.f, f.nf);
    if (f.kbd) kbds++;
    if (hasVolumeKeys(f)) usable++;
    if (usb_host_transfer_alloc(f.mps ? f.mps : 64, 0, &f.x) != ESP_OK) continue;
    f.x->num_bytes = f.mps ? f.mps : 64;
    f.x->device_handle = dev;
    f.x->bEndpointAddress = f.ep;
    f.x->callback = inCb;
    f.x->context = &f;
    f.busy = usb_host_transfer_submit(f.x) == ESP_OK;
    if (f.busy) open++;
  }
  if (cx) usb_host_transfer_free(cx);
  present = open > 0;
  mousePresent = mice > 0;
  kbdPresent = kbds > 0;
  snprintf(devName, sizeof devName, "%04x:%04x", dd ? dd->idVendor : 0, dd ? dd->idProduct : 0);
  state = present ? (kbds ? (mice ? 7 : 6) : (mice ? 5 : (usable ? 1 : 2))) : 2;
  Serial.printf("[usb] opened %s\n", devName);
  Serial.printf("[usb] device %04x:%04x: %d HID interface(s) open, %s%s%s\n", dd ? dd->idVendor : 0, dd ? dd->idProduct : 0,
                open, mice ? "a mouse, " : "", kbds ? "a keyboard, " : "", usable ? "volume keys found" : "no volume keys in its descriptor (watching for them anyway)");
}

void libTask(void*) {
  for (;;) {
    uint32_t flags = 0;
    usb_host_lib_handle_events(portMAX_DELAY, &flags);
    if (flags & USB_HOST_LIB_EVENT_FLAGS_NO_CLIENTS) usb_host_device_free_all();
  }
}

// ---- the port itself, for the log, and a retry when a device is seen but doesn't start ----
// The USB library only logs errors in this build, so the port register tells what happens:
// connected, enabled (reset done), speed, power and the D+/D- lines.
void setFullSpeedOnly(bool on) {
  usb_dwc_dev_t* hw = USB_DWC_LL_GET_HW(0);
  hw->hcfg_reg.fslssupp = on ? 1 : 0;
}

void portWatch() {
  static uint32_t last = 0xFFFFFFFF, connAt = 0, retryAt = 0;
  static int tries = 0;
  usb_dwc_dev_t* hw = USB_DWC_LL_GET_HW(0);
  usb_dwc_hprt_reg_t h;
  h.val = hw->hprt_reg.val;
  uint32_t v = (h.prtconnsts << 0) | (h.prtena << 1) | (h.prtpwr << 2) | (h.prtspd << 3);   // not the line states
  if (v != last) {
    static const char* const SP[] = {"high", "full", "low", "?"};
    Serial.printf("[usb] port: %s, %s, power %s, %s speed, lines D+%d D-%d, full speed only %s\n",
                  h.prtconnsts ? "device connected" : "nothing connected", h.prtena ? "enabled" : "not enabled",
                  h.prtpwr ? "on" : "off", SP[h.prtspd & 3], (h.prtlnsts & 1) ? 1 : 0, (h.prtlnsts & 2) ? 1 : 0,
                  hw->hcfg_reg.fslssupp ? "on" : "off");
    if (h.prtconnsts && !(last & 1)) { connAt = millis(); tries = 0; }
    if (!h.prtconnsts) { connAt = 0; tries = 0; if (state == 4) state = 0; }
    last = v;
  }
  // seen but not started within 3 s: power the port off and on, alternating the full-speed-only
  // setting, up to 6 times
  if (h.prtconnsts && !dev && connAt && millis() - connAt > 4000 && tries < 6 && millis() - retryAt > 4000) {
    tries++;
    retryAt = millis();
    state = 4;
    bool fs = tries % 2 == 1;
    Serial.printf("[usb] the device did not start up: power-cycling the port (try %d, full speed only %s)\n", tries, fs ? "on" : "off");
    usb_host_lib_set_root_port_power(false);
    vTaskDelay(pdMS_TO_TICKS(400));
    setFullSpeedOnly(fs);
    usb_host_lib_set_root_port_power(true);
    connAt = millis();
    last = 0xFFFFFFFF;
  }
}

void clientTask(void*) {
  usb_host_client_config_t cc = {};
  cc.is_synchronous = false;
  cc.max_num_event_msg = 5;
  cc.async.client_event_callback = clientEvent;
  cc.async.callback_arg = nullptr;
  if (usb_host_client_register(&cc, &client) != ESP_OK) { Serial.println("[usb] client failed"); state = 3; vTaskDelete(nullptr); }
  // the root port half a second after the socket's 5 V (begin()), so a knob plugged in at
  // power-up enumerates too
  vTaskDelay(pdMS_TO_TICKS(500));
  setFullSpeedOnly(false);                      // first the usual way; the retries alternate
  esp_err_t pe = usb_host_lib_set_root_port_power(true);
  Serial.printf("[usb] root port power: %s, full speed only %s\n", pe == ESP_OK ? "on" : esp_err_to_name(pe),
                USB_DWC_LL_GET_HW(0)->hcfg_reg.fslssupp ? "set" : "NOT set");
  for (;;) {
    usb_host_client_handle_events(client, pdMS_TO_TICKS(50));
    portWatch();
    if (gone) { closeDevice(); gone = false; }
    if (newAddr && !dev) { uint8_t a = newAddr; newAddr = 0; openDevice(a); }
  }
}

// Arduino-ESP32 3.3.11's libraries are built with the enumeration filter on, and with no filter
// set, enumeration hangs before NEW_DEV without a word (arduino-esp32 issue #12778). Accept every
// device, in its first configuration.
bool enumFilter(const usb_device_desc_t* d, uint8_t* bConfigurationValue) {
  Serial.printf("[usb] enumerating %04x:%04x\n", d ? d->idVendor : 0, d ? d->idProduct : 0);
  *bConfigurationValue = 1;
#if HPSDR_OK
  if (d) *bConfigurationValue = ue::cfgFor(d->idVendor, d->idProduct);   // an Ethernet adapter's CDC-ECM one
#endif
  return true;
}

// The USB-A port's 5 V (USB5V_EN, pin 3 of the IO expander at 0x44). M5Unified leaves the pin an
// input and its setExtOutput(ext_USB) only sets the pull-up, which may not switch the 5 V: make it
// an output and drive it. Off unless SETUP's "USB-A port" is on: the boost converter behind it runs
// warm even with nothing plugged in.
void setPower(bool on) {
  auto& ioe = M5.getIOExpander(1);
  ioe.setHighImpedance(3, false);
  ioe.setPullMode(3, on ? m5::IOExpander_Base::pull_up : m5::IOExpander_Base::pull_down);
  ioe.digitalWrite(3, on);
  bool ok = ioe.setDirection(3, true);
  if (!on) state = 0;                            // nothing can be connected now
  Serial.printf("[usb] USB-A 5 V %s (%s)\n", on ? "on" : "off", ok ? "ok" : "the IO expander did not answer");
}

void begin() {
  usb_host_config_t hc = {};
  hc.skip_phy_setup = false;
  hc.root_port_unpowered = true;
  hc.intr_flags = ESP_INTR_FLAG_LEVEL1;
  hc.enum_filter_cb = enumFilter;
  esp_err_t e = usb_host_install(&hc);
  if (e != ESP_OK) { Serial.printf("[usb] host install failed: %d\n", e); state = 3; return; }
  setPower(S.usbPwr);                            // 5 V only when SETUP's "USB-A port" is on
  xTaskCreatePinnedToCore(libTask, "usbhost", 4096, nullptr, 5, nullptr, 0);
  xTaskCreatePinnedToCore(clientTask, "usbknob", 6144, nullptr, 4, nullptr, 0);
  Serial.println("[usb] USB-A host ready for a volume knob");
}

}  // namespace uk
