// M5Stack Tab5, HL2 build (tab5-hpsdr): a USB Ethernet adapter on the USB-A port, for a cable
// straight to the Hermes Lite 2 (or a switch), with the Wi-Fi still up for the web page.
//
// The adapter has to offer CDC-ECM, the standard "driverless" USB Ethernet class: Realtek
// RTL8152 / RTL8153 (most USB-C and USB-A gigabit dongles) and WCH CH397 do, in their second
// configuration. Adapters that only speak a vendor protocol (ASIX AX88179 and AX88772) or NCM
// (RTL8156, 2.5 Gb) are named in the log and left alone. ECM carries plain Ethernet frames: one
// frame per bulk transfer each way, ended by a short (or zero-length) packet.
//
// The Tab5 is 192.168.73.1 on the cable and hands out addresses (a DHCP server), so a Hermes Lite
// set to DHCP (the factory setting) takes 192.168.73.x. A radio that kept a fixed address, or
// fell back to its 169.254 one, still answers the discovery broadcast sent out of the cable; the
// Tab5 then moves onto that radio's network (169.254.73.1/16, or .250 of a fixed /24) to reach
// it. The cable's network never becomes the default route, so the web page, the spots, the
// over-the-air update and so on stay on the Wi-Fi.
// (part of the firmware build unit: included by ui_tab5/usb_knob.h, inside nothing)
#pragma once
#if HPSDR_OK
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_mac.h"
#include "lwip/udp.h"
#include "lwip/pbuf.h"
#include "lwip/netif.h"
#include "lwip/ip_addr.h"

namespace uk {
extern usb_host_client_handle_t client;
bool control(usb_transfer_t* x, uint8_t reqType, uint8_t req, uint16_t value, uint16_t index, uint16_t len);
}

namespace ue {

volatile bool up = false;                 // frames flowing both ways
esp_netif_t* nif = nullptr;
usb_device_handle_t dev = nullptr;
uint8_t ctlIf = 0, dataIf = 0, dataAlt = 0, epIn = 0, epOut = 0;
uint16_t mpsOut = 64;
uint8_t mac[6] = {};
char info[48] = "";                       // for SETUP: "0bda:8153, Tab5 192.168.73.1"
uint16_t vid = 0, pid = 0;
uint32_t myIp = 0, myMask = 0;            // the Tab5 on the cable (network byte order)
const int NRX = 4, NTX = 8, RXLEN = 2048, TXLEN = 1600;
usb_transfer_t* rx[NRX] = {};
usb_transfer_t* tx[NTX] = {};
volatile bool rxBusy[NRX] = {};
volatile uint16_t txUsed = 0;             // a bit per transfer in tx[] that's out
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
uint32_t rxFrames = 0, txFrames = 0, txFull = 0;   // (for the log)

// ---- the configuration's interfaces: a CDC-ECM control interface and its data interface ----
struct Ecm { int ctl = -1, data = -1, alt = 0, macIdx = 0; uint8_t in = 0, out = 0; uint16_t outMps = 0; bool ncm = false, vendor = false; };

bool parse(const uint8_t* p, int total, Ecm& e) {
  int cls = -1, sub = -1, curIf = -1, curAlt = 0;
  uint8_t in = 0, out = 0; uint16_t omps = 0;
  auto finish = [&]() {
    if (cls == 0x0A && in && out && e.data < 0) { e.data = curIf; e.alt = curAlt; e.in = in; e.out = out; e.outMps = omps; }
  };
  for (int i = 0; i + 2 <= total;) {
    int len = p[i], type = p[i + 1];
    if (len < 2 || i + len > total) break;
    if (type == 4 && len >= 9) {                         // interface
      finish();
      curIf = p[i + 2]; curAlt = p[i + 3]; cls = p[i + 5]; sub = p[i + 6]; in = out = 0;
      if (cls == 2 && sub == 6 && e.ctl < 0) e.ctl = curIf;
      if (cls == 2 && sub == 0x0D) e.ncm = true;
      if (cls == 0xFF) e.vendor = true;
    } else if (type == 0x24 && len >= 4 && p[i + 2] == 0x0F && cls == 2 && sub == 6) {
      e.macIdx = p[i + 3];                               // Ethernet functional descriptor: iMACAddress
    } else if (type == 5 && len >= 7 && cls == 0x0A && (p[i + 3] & 3) == 2) {   // bulk, on a data interface
      if (p[i + 2] & 0x80) in = p[i + 2];
      else { out = p[i + 2]; omps = (p[i + 4] | (p[i + 5] << 8)) & 0x7FF; }
    }
    i += len;
  }
  finish();
  return e.ctl >= 0 && e.data >= 0;
}

// ---- the adapters that need another configuration: learned here, used at the next enumeration ----
struct Learned { uint32_t id; uint8_t cfg; };
Learned learned[4] = {};
uint8_t cfgFor(uint16_t vid, uint16_t pid) {
  for (auto& l : learned) if (l.id == ((uint32_t)vid << 16 | pid)) return l.cfg;
  return 1;
}
void learn(uint16_t vid, uint16_t pid, uint8_t cfg) {
  for (auto& l : learned) if (!l.id || l.id == ((uint32_t)vid << 16 | pid)) { l.id = (uint32_t)vid << 16 | pid; l.cfg = cfg; return; }
}

// Looks through the device's other configurations for CDC-ECM. Returns its bConfigurationValue, or 0.
uint8_t findEcmConfig(usb_transfer_t* cx, int nCfg) {
  uint8_t* d = cx->data_buffer + sizeof(usb_setup_packet_t);
  for (int k = 0; k < nCfg && k < 4; k++) {
    if (!uk::control(cx, 0x80, 0x06, 0x0200 | k, 0, 9)) continue;            // the header: its total length
    int total = d[2] | (d[3] << 8), val = d[5];
    if (total > 1000) total = 1000;
    if (!uk::control(cx, 0x80, 0x06, 0x0200 | k, 0, total)) continue;
    Ecm e;
    if (parse(d, cx->actual_num_bytes - sizeof(usb_setup_packet_t), e)) return (uint8_t)val;
  }
  return 0;
}

// ---- frames from the adapter into lwIP ----
void freeRx(void*, void* b) { free(b); }

void rxCb(usb_transfer_t* x) {
  int k = (int)(intptr_t)x->context;
  bool ok = x->status == USB_TRANSFER_STATUS_COMPLETED;
  if (ok && up && nif && x->actual_num_bytes >= 14) {
    int n = x->actual_num_bytes;
    void* b = malloc(n);                                 // (lwIP hands it back to freeRx)
    if (b) { memcpy(b, x->data_buffer, n); esp_netif_receive(nif, b, n, nullptr); rxFrames++; }
  }
  if ((ok || x->status == USB_TRANSFER_STATUS_OVERFLOW) && up) {
    x->num_bytes = RXLEN;
    if (usb_host_transfer_submit(x) == ESP_OK) return;
  }
  rxBusy[k] = false;
}

// ---- frames from lwIP out to the adapter (called on lwIP's own task) ----
void txCb(usb_transfer_t* x) {
  int k = (int)(intptr_t)x->context;
  portENTER_CRITICAL(&mux);
  txUsed &= ~(1u << k);
  portEXIT_CRITICAL(&mux);
}

esp_err_t transmit(void*, void* buf, size_t len) {
  if (len > TXLEN) return ESP_ERR_INVALID_SIZE;
  int k = -1;
  portENTER_CRITICAL(&mux);
  if (up) for (int i = 0; i < NTX; i++) if (tx[i] && !(txUsed & (1u << i))) { k = i; txUsed |= 1u << i; break; }
  portEXIT_CRITICAL(&mux);
  if (k < 0) { txFull++; return up ? ESP_ERR_NO_MEM : ESP_FAIL; }
  usb_transfer_t* x = tx[k];
  memcpy(x->data_buffer, buf, len);
  x->num_bytes = len;
  x->flags = (len % mpsOut) == 0 ? USB_TRANSFER_FLAG_ZERO_PACK : 0;   // ECM: a short packet ends each frame
  if (usb_host_transfer_submit(x) != ESP_OK) { txCb(x); return ESP_FAIL; }
  txFrames++;
  return ESP_OK;
}

struct Glue { esp_netif_driver_base_t base; } glue;
esp_err_t postAttach(esp_netif_t* n, esp_netif_iodriver_handle h) {
  ((Glue*)h)->base.netif = n;
  esp_netif_driver_ifconfig_t ic = {};
  ic.handle = h;
  ic.transmit = transmit;
  ic.driver_free_rx_buffer = freeRx;
  return esp_netif_set_driver_config(n, &ic);
}

void setAddr(uint8_t a, uint8_t b, uint8_t c, uint8_t d, int prefix) {
  esp_netif_ip_info_t ip = {};
  esp_netif_set_ip4_addr(&ip.ip, a, b, c, d);
  ip.netmask.addr = prefix == 16 ? PP_HTONL(0xFFFF0000) : PP_HTONL(0xFFFFFF00);
  ip.gw.addr = 0;
  myIp = ip.ip.addr; myMask = ip.netmask.addr;
  esp_netif_set_ip_info(nif, &ip);
}

// the cable's network interface: made at the first plug-in, kept after
void netifUp() {
  if (!nif) {
    esp_netif_init();
    esp_netif_inherent_config_t base = ESP_NETIF_INHERENT_DEFAULT_ETH();
    base.flags = (esp_netif_flags_t)(ESP_NETIF_DHCP_SERVER | ESP_NETIF_FLAG_AUTOUP);
    static esp_netif_ip_info_t ip;
    esp_netif_set_ip4_addr(&ip.ip, 192, 168, 73, 1);
    esp_netif_set_ip4_addr(&ip.gw, 192, 168, 73, 1);
    esp_netif_set_ip4_addr(&ip.netmask, 255, 255, 255, 0);
    myIp = ip.ip.addr; myMask = ip.netmask.addr;
    base.ip_info = &ip;
    base.get_ip_event = 0;
    base.lost_ip_event = 0;
    base.if_key = "USBETH";
    base.if_desc = "usb ethernet";
    base.route_prio = 1;                                 // never the default route: the Wi-Fi stays it
    esp_netif_config_t cfg = {};
    cfg.base = &base;
    cfg.stack = ESP_NETIF_NETSTACK_DEFAULT_ETH;
    nif = esp_netif_new(&cfg);
    if (!nif) { Serial.println("[eth] could not make the network interface"); return; }
    glue.base.post_attach = postAttach;
    esp_netif_attach(nif, &glue);
    esp_netif_set_mac(nif, mac);
    esp_netif_action_start(nif, nullptr, 0, nullptr);
  } else {
    esp_netif_set_mac(nif, mac);
  }
  up = true;
  esp_netif_action_connected(nif, nullptr, 0, nullptr);
  esp_err_t d = esp_netif_dhcps_start(nif);
  Serial.printf("[eth] up: Tab5 %s on the cable, DHCP server %s\n", IPAddress(myIp).toString().c_str(),
                d == ESP_OK || d == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED ? "on" : esp_err_to_name(d));
}

// ---- open and close (on the USB client task) ----
bool open(usb_device_handle_t d, const Ecm& e, uint16_t v, uint16_t pr) {
  dev = d; vid = v; pid = pr; ctlIf = e.ctl; dataIf = e.data; dataAlt = e.alt; epIn = e.in; epOut = e.out;
  mpsOut = e.outMps ? e.outMps : 64;
  usb_transfer_t* cx = nullptr;
  usb_host_transfer_alloc(256 + sizeof(usb_setup_packet_t), 0, &cx);
  bool macOk = false;
  if (cx && e.macIdx && uk::control(cx, 0x80, 0x06, 0x0300 | e.macIdx, 0x0409, 255)) {
    const uint8_t* s = cx->data_buffer + sizeof(usb_setup_packet_t);   // UTF-16: "00E04C680123"
    int n = (cx->actual_num_bytes - sizeof(usb_setup_packet_t) - 2) / 2;
    if (n >= 12) {
      macOk = true;
      for (int i = 0; i < 6; i++) {
        int v = 0;
        for (int j = 0; j < 2; j++) {
          char c = (char)s[2 + 2 * (2 * i + j)];
          int h = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : (c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1));
          if (h < 0) macOk = false;
          v = v * 16 + (h < 0 ? 0 : h);
        }
        mac[i] = (uint8_t)v;
      }
    }
  }
  if (!macOk) esp_read_mac(mac, ESP_MAC_ETH);           // none given: the Tab5's own Ethernet MAC
  bool ok = usb_host_interface_claim(uk::client, d, ctlIf, 0) == ESP_OK;
  ok = ok && usb_host_interface_claim(uk::client, d, dataIf, dataAlt) == ESP_OK;   // (the alternate with the endpoints)
  if (ok && cx) uk::control(cx, 0x21, 0x43, 0x000E, ctlIf, 0);   // SET_ETHERNET_PACKET_FILTER: ours, broadcast, multicast
  if (cx) usb_host_transfer_free(cx);
  if (!ok) { Serial.println("[eth] the adapter's interfaces could not be claimed"); dev = nullptr; return false; }
  for (int k = 0; k < NTX; k++) {
    if (!tx[k] && usb_host_transfer_alloc(TXLEN, 0, &tx[k]) != ESP_OK) { tx[k] = nullptr; continue; }
    tx[k]->device_handle = d; tx[k]->bEndpointAddress = epOut; tx[k]->callback = txCb; tx[k]->context = (void*)(intptr_t)k;
  }
  txUsed = 0;
  netifUp();
  int n = 0;
  for (int k = 0; k < NRX; k++) {
    if (!rx[k] && usb_host_transfer_alloc(RXLEN, 0, &rx[k]) != ESP_OK) { rx[k] = nullptr; continue; }
    rx[k]->device_handle = d; rx[k]->bEndpointAddress = epIn; rx[k]->num_bytes = RXLEN;
    rx[k]->callback = rxCb; rx[k]->context = (void*)(intptr_t)k;
    rxBusy[k] = usb_host_transfer_submit(rx[k]) == ESP_OK;
    if (rxBusy[k]) n++;
  }
  snprintf(info, sizeof info, "%04x:%04x, Tab5 %s", vid, pid, IPAddress(myIp).toString().c_str());
  Serial.printf("[eth] adapter %04x:%04x (CDC-ECM), MAC %02X:%02X:%02X:%02X:%02X:%02X%s, %d receive transfers out\n", vid, pid,
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], macOk ? "" : " (the Tab5's)", n);
  return true;
}

void close() {
  if (!dev) return;
  portENTER_CRITICAL(&mux);
  up = false;
  portEXIT_CRITICAL(&mux);
  if (nif) { esp_netif_dhcps_stop(nif); esp_netif_action_disconnected(nif, nullptr, 0, nullptr); }
  usb_host_endpoint_halt(dev, epIn);  usb_host_endpoint_flush(dev, epIn);
  usb_host_endpoint_halt(dev, epOut); usb_host_endpoint_flush(dev, epOut);
  uint32_t t0 = millis();
  auto busy = [] { for (int k = 0; k < NRX; k++) if (rxBusy[k]) return true; return txUsed != 0; };
  while (busy() && millis() - t0 < 600) usb_host_client_handle_events(uk::client, pdMS_TO_TICKS(10));
  bool stuck = busy();
  usb_host_interface_release(uk::client, dev, dataIf);
  usb_host_interface_release(uk::client, dev, ctlIf);
  if (!stuck) {                                         // (a transfer still out is left, not freed under it)
    for (auto& x : rx) if (x) { usb_host_transfer_free(x); x = nullptr; }
    for (auto& x : tx) if (x) { usb_host_transfer_free(x); x = nullptr; }
  }
  dev = nullptr;
  info[0] = 0;
  Serial.printf("[eth] adapter unplugged (%lu frames in, %lu out)\n", (unsigned long)rxFrames, (unsigned long)txFrames);
}

// ---- finding the radio on the cable: a discovery broadcast out of this interface only ----
struct udp_pcb* pcb = nullptr;
volatile uint32_t foundIp = 0;

void discRecv(void*, struct udp_pcb*, struct pbuf* p, const ip_addr_t* addr, u16_t) {
  uint8_t r[4] = {};
  if (p && pbuf_copy_partial(p, r, 3, 0) == 3 && r[0] == 0xEF && r[1] == 0xFE && (r[2] == 0x02 || r[2] == 0x03))
    foundIp = ip_2_ip4(addr)->addr;
  if (p) pbuf_free(p);
}

esp_err_t discSend(void*) {
  struct netif* n = nif ? (struct netif*)esp_netif_get_netif_impl(nif) : nullptr;
  if (!n) return ESP_FAIL;
  if (!pcb) {
    pcb = udp_new();
    if (!pcb) return ESP_FAIL;
    udp_bind(pcb, IP_ANY_TYPE, 0);
    udp_recv(pcb, discRecv, nullptr);
  }
  struct pbuf* p = pbuf_alloc(PBUF_TRANSPORT, 63, PBUF_RAM);
  if (!p) return ESP_FAIL;
  memset(p->payload, 0, 63);
  ((uint8_t*)p->payload)[0] = 0xEF; ((uint8_t*)p->payload)[1] = 0xFE; ((uint8_t*)p->payload)[2] = 0x02;
  err_t e = udp_sendto_if(pcb, p, IP_ADDR_BROADCAST, 1024, n);
  pbuf_free(p);
  return e == ERR_OK ? ESP_OK : ESP_FAIL;
}

// the radio's address on the cable, moving the Tab5 onto its network when it has its own
bool find(uint32_t& ipOut) {
  if (!up || !nif) return false;
  foundIp = 0;
  for (int t = 0; t < 2 && !foundIp; t++) {
    esp_netif_tcpip_exec(discSend, nullptr);
    uint32_t t0 = millis();
    while (!foundIp && millis() - t0 < 600) vTaskDelay(pdMS_TO_TICKS(10));
  }
  uint32_t ip = foundIp;
  if (!ip) return false;
  if ((ip & myMask) != (myIp & myMask)) {               // a fixed or 169.254 address: join its network
    uint8_t a = ip & 0xFF, b = (ip >> 8) & 0xFF, c = (ip >> 16) & 0xFF, d = ip >> 24;
    esp_netif_dhcps_stop(nif);
    if (a == 169 && b == 254) setAddr(169, 254, 73, (c == 73 && d == 1) ? 2 : 1, 16);
    else setAddr(a, b, c, d == 250 ? 251 : 250, 24);
    snprintf(info, sizeof info, "%04x:%04x, Tab5 %s", vid, pid, IPAddress(myIp).toString().c_str());
    Serial.printf("[eth] the radio keeps its own address, %s: the Tab5 is %s on the cable now\n",
                  IPAddress(ip).toString().c_str(), IPAddress(myIp).toString().c_str());
  }
  ipOut = ip;
  return true;
}

bool present() { return dev != nullptr; }
bool linkUp() { return up; }
const char* infoText() { return info; }
}  // namespace ue

bool ethUp() { return ue::up; }
bool ethFind(IPAddress& ip) {
  uint32_t a = 0;
  if (!ue::find(a)) return false;
  ip = IPAddress(a);
  return true;
}
#endif
