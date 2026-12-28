# jeSDR Companion Display (CYD)

[![Build firmware and web flasher](https://github.com/drexjj/jeSDR-Companion-Display-CYD/actions/workflows/build.yml/badge.svg)](https://github.com/drexjj/jeSDR-Companion-Display-CYD/actions/workflows/build.yml)

**Install from your browser: [drexjj.github.io/jeSDR-Companion-Display-CYD](https://drexjj.github.io/jeSDR-Companion-Display-CYD/)**
(Chrome or Edge on a desktop computer, display connected by USB.)

A touchscreen version of jeSDR's main screen for the sBitx. It connects to the radio over Wi-Fi,
and you don't install anything on the radio.

## Supported boards
Choose the matching board in the web flasher, or build its PlatformIO environment. In the Arduino IDE,
uncomment the board's line in `jesdr_cyd/config.h`. Pins and drivers for each board are in
`jesdr_cyd/boards.h`.

**The original 2.8" boards** (tested):

| Board | How to tell | PlatformIO env | Arduino IDE (`config.h`) |
|---|---|---|---|
| 2.8" ESP32-32E module (E32R28T) | "ESP32-32E" printed on the module | `esp32-32e` (default) | `BOARD_ESP32_32E` |
| same, newer E32R28T-1 with ST7789 | garbled or blank picture with the build above | `esp32-32e-st7789` | `BOARD_ESP32_32E` + `PANEL_ST7789` |
| ESP32-2432S028R "Cheap Yellow Display" | one micro-USB port | `cyd` | `BOARD_CYD` |
| ESP32-2432S028R, two-port version | micro-USB **and** USB-C | `cyd2usb` | `BOARD_CYD2USB` |
| same, if the picture is garbled or blank | (some two-port boards use an ST7789 panel) | `cyd2usb-st7789` | `BOARD_CYD2USB` + `PANEL_ST7789` |

**More boards** (new: built from the makers' pin maps, not yet tested on hardware by this project; please
report how yours does):

| Board | Screen | Touch | PlatformIO env | Arduino IDE (`config.h`) |
|---|---|---|---|---|
| DIYmalls / Guition JC2432W328C | 2.8" 320x240 ST7789 | capacitive (CST820) | `jc2432w328c` | `BOARD_JC2432W328C` |
| Sunton ESP32-2432S032C | 3.2" 320x240 ST7789 | capacitive (GT911) | `cyd32c` | `BOARD_CYD32C` |
| Freenove FNK0103 | 3.2" 320x240 ST7789 | resistive | `fnk0103` | `BOARD_FNK0103` |
| Sunton ESP32-3248S035R | 3.5" 480x320 ST7796 | resistive | `cyd35r` | `BOARD_CYD35R` |
| Sunton ESP32-3248S035C | 3.5" 480x320 ST7796 | capacitive (GT911) | `cyd35c` | `BOARD_CYD35C` |
| AWOK 2.4" (ESP32 Marauder v6.1 layout) | 2.4" 320x240 ILI9341 | resistive | `awok` | `BOARD_AWOK` |
| RL Phantom 2.4" (Sunton ESP32-2432S024R) | 2.4" 320x240 ILI9341 | resistive | `rlphantom` | `BOARD_RLPHANTOM` |
| Freenove ESP32-S3 Display 2.8" (FNK0104B) | 2.8" 320x240 ILI9341 | capacitive (FT6336) | `fnk0104b` | `BOARD_FNK0104B` |
| Freenove ESP32-S3 Display 3.5" (FNK0104N) | 3.5" 480x320 ST77922 (QSPI) | capacitive (built in) | `fnk0104n` | `BOARD_FNK0104N` |
| Elecrow CrowPanel **Advance** 7.0" (ESP32-S3) | 7" 800x480 RGB | capacitive (GT911) | `crowpanel7` | `BOARD_CROWPANEL7` |
| M5Stack Tab5 (ESP32-P4) | 5" 1280x720 MIPI-DSI | capacitive | `tab5` | `BOARD_TAB5` |

How the bigger screens are used: the 3.5" boards lay the interface out at their full 480x320 (a taller
waterfall) and the CrowPanel shows a 400x240 layout at twice the size; these support all four
rotations. The Tab5 has its own screen at the full 1280x720, in landscape either way up (see
[M5Stack Tab5](#m5stack-tab5)).

### M5Stack Tab5
The Tab5 runs its own screen, built for its 5" display, on M5Stack's own libraries (M5Unified, M5GFX):
- **Main screen:** BAND, MODE, SETUP and (with radio audio on) a hold-to-talk PTT button; the
  frequency; a status line with the link, VFO lock, audio, supply, battery, address and clock (tap the
  clock for Conditions); the S-meter; a full-width spectrum and waterfall (tap a signal to tune to it,
  drag sideways to tune by the drag); the control tiles with PAGE; and TUNE DOWN, FREQ, TUNE UP,
  LOG, SPAN and LOCK. FREQ opens a keypad: type the frequency, then MHz or kHz. Tap a digit
  of the frequency to make it the tuning step (it's underlined). LOG opens jeSDR's logbook on a new
  contact. On the Tab5 the MORE page has a CONDITIONS tile in place of LOG: it shows the solar flux
  and opens the Conditions page.
- **USB knob:** plug a USB volume knob (such as the AIMOS AM-U001) into the USB-A port and it works
  like the CYD's tuning knob. Turning it tunes by the tuning step (a fast spin takes bigger strides),
  or adjusts the control whose panel is open: tap SPKR, IF GAIN, NR ... and turn. Pressing it moves
  to the next tuning step; holding it locks the VFO, on knobs that report how long they're held. On
  the FT8 decodes and macros pages it sets the speaker volume. The status line shows KNOB when one
  is found.
- **Wired knob (KY-040):** wire it to the ExtPort1 terminal block on the side: CLK to G49, DT to
  G50, SW to G1, + to 3V3 and GND to GND (never to 5V or HVIN). Then turn it on in SETUP > Tuning
  knob on the Tab5 (or the web page's Tuning knob section), where the pins, steps per click and
  direction can be changed. It works like the USB knob.
- **USB keyboard:** a wired keyboard or a wireless one's receiver on the USB-A port. It types into
  every text box (Enter is OK, Esc goes back, Backspace deletes). On the main screen: Left / Right
  tune by the step (Shift for ten steps) or adjust the open control, Up / Down change the tuning
  step, Page Up / Page Down change band, and typing a number enters a frequency (Enter: kHz from
  100 up, otherwise MHz; or end it with K or M). Letters open pages: **B** band, **M** mode, **L**
  log, **S** spots, **D** FT8 decodes, **C** conditions, **H** who heard me, **F** frequency, **K**
  VFO lock; Tab moves to the next control page and Esc goes back anywhere. On the log form, type to
  fill in the call, Tab moves to the next box, and Enter logs the contact. In RTTY, PSK, JTTY and JS8
  typing goes to the message line instead (Enter sends it, F1 to F8 send the macros, and Ctrl plus
  a letter opens its page). Arrow keys and Backspace
  repeat while held. The status line shows KEYBOARD. The port takes one device at a time, so
  a keyboard replaces the knob or mouse (a keyboard with a touchpad, or a combined receiver, gives
  both keyboard and mouse).
- **USB mouse:** a wired mouse or a wireless one's receiver (such as Logitech Unifying) on the USB-A
  port brings up a pointer. The left button is a finger: tap, hold and drag as on the screen. The
  wheel turns like the knob (tunes, or adjusts the open control), the right button moves to the
  next tuning step and the middle button locks the VFO. The pointer hides after 20 seconds idle.
- **SETUP** is on the screen: Wi-Fi (a network list and a keyboard), jeSDR's address, rotation
  (landscape flipped by default, or landscape), your call and grid (jeSDR's MYCALL and MYGRID), the
  waterfall and spectrum settings, spots, guards,
  brightness and dimming, night theme, solar data, speaker (radio audio) and volume, firmware updates,
  power (battery, power off, restart) and reset. On a fresh install it opens by itself.
- **Digital modes get their own main screen.** In FT8, FT4 and FT2 the waterfall becomes a strip and
  the space goes to the band activity (every decode, with NEW / NEW BAND / WKD) and a QSO box (the
  station being worked, what jeSDR is sending, CQ, ANSWER, LOG, HALT). In RTTY and PSK it shows the
  received text (what you sent in amber), a line to type into with SEND, STOP and CLEAR, and the
  eight macros (F1 to F8 on a USB keyboard). JTTY shows a line per signal with its offset; JS8 shows
  band activity and messages, with a line for JS8Call. Tap the waterfall strip to move the transmit
  offset there. The text comes live from jeSDR's web interface (with its web password, if set).
- **Screens** behind the tiles: FT8/FT4 decodes (answer, CQ, LOG, HALT), spots on the band (tap to
  tune, LOG to log), macros, memories, jeSDR's logbook (log, browse, search, edit), who heard me
  (world map) and conditions (with the grey line).
- Touch needs no calibration.

Notes on the new boards:
- **First start:** they ask for the four-tap touch calibration once, because each controller's axes
  differ from batch to batch. A finger is fine on the capacitive ones.
- **Colors:** if the picture looks inverted or red and blue are swapped, change **SETUP > Invert colors**
  or **SETUP > Swap red/blue** (SPI panels). No rebuild needed.
- **CrowPanel:** it must be the *Advance* 7.0" with the ESP32-S3 (800x480). The plain HMI 7.0" and the
  ESP32-P4 CrowPanels are different boards.
- **Tab5:** Wi-Fi goes through its ESP32-C6. If the C6's radio firmware is older than this build needs,
  the display downloads Espressif's matching version once after connecting, then restarts.

| jeSDR interface | Port | Used for |
|---|---|---|
| Hamlib rigctld | TCP 4532 | frequency, mode, filter, S-meter, power, SWR, TX state; tuning, band and mode changes |
| TCI (WebSocket) | TCP 50001 | IQ samples for the waterfall and the CW decoder; RIT, XIT, notch |
| jeSDR console | TCP 8081 | jeSDR's own modes (FT8, FT4, FT2, RTTY, PSK...), registering for the decode feed |
| WSJT-X UDP (from jeSDR) | UDP 2237 | FT8 / FT4 / FT2 decodes shown in the decode list |

## Main screen
```
┌───────┬────────┬──────────────────────────────┐
│ BAND  │  MODE  │            7.074.000         │  tap a digit = tuning step
├───────┴────────┴──────────────────────────────┤
│● IQ [STEP 1k][SPLIT][RIT-120][NR]  09:32 15:32z│  status badges
│ ▮▮▮▮▮▮▮▮▮▮▮▮▮░░░░░░░░░             S7 -85 dBm  │
├────────────────────────────────────────────────┤
│ spectrum + waterfall (tap to tune)             │  adjust panel opens here
├───────┬───────┬───────┬───────┬────────────────┤
│ VOL   │IF GAIN│ AGC   │FILTER │ PAGE  RX ●○○○  │  operator controls (paged)
│ 60%   │ 60    │ MED   │ 2.7k  │                │
├───────┼───────┼───────┼───────┼────────────────┤
│ TUNE ◄│ FREQ  │ TUNE ►│ LOCK  │ SETUP          │  navigation
└───────┴───────┴───────┴───────┴────────────────┘
```
- **BAND**: opens a band sheet (80–10 m). Each band shows the last frequency you used there.
- **MODE**: opens a mode sheet with all of jeSDR's modes: USB, LSB, CW, CWR, AM, FM, DIGI, FT8, FT4,
  FT2, RTTY, PSK, JTTY, RADE and JS8. The modes from FT8 on exist only in jeSDR. They're switched through
  jeSDR's console (port 8081) and are grayed out if the console can't be reached. The MODE button
  shows jeSDR's real mode, e.g. FT8 rather than the USB that Hamlib reports.
- **Frequency**: tap a digit to make it the tuning step. The digit is underlined, and the STEP badge shows the size.
- **TUNE ◄ / ►**: tap to move one step, or hold to keep tuning.
- **FREQ**: opens a keypad for direct entry. Type the number and finish with **MHz** or **kHz**,
  e.g. `14.074` MHz or `7074` kHz. The range is 0.1–60 MHz. ESC cancels.
- **Status line**: link state plus badges for STEP, SPLIT, RIT/XIT offset, NR, NB, ANF, AGC and LOCK.
- **Waterfall**: a live spectrum and waterfall from jeSDR's TCI IQ stream. Tap a signal to tune to it.
  - **Peak hold**: an amber trace over the spectrum holds each peak for 1 to 5 seconds (SETUP > Peak hold).
  - **Black level and contrast**: SETUP > WF black level darkens or brightens the background; SETUP >
    WF contrast sets how quickly signals reach full color. Useful in noisy locations.
  - **Band plan**: a thin strip along the bottom of the spectrum shows the IARU band plan around the dial:
    blue = CW, amber = narrow-band digital, green = phone / all modes, dark red = outside the band.
    Amber and purple brackets mark the FT8 and FT4 sub-bands (dial to dial + 3 kHz). The region comes
    from your grid in jeSDR, or set it in SETUP > Band plan. It is a simplified guide: your country's
    rules come first.
  - **Spots**: callsigns of spotted stations appear along the top of the spectrum, at their frequency.
    Green = POTA activators, blue = DX cluster, gray = Reverse Beacon Network skimmers. A label dims
    when the spot is getting old. Tap a label to tune exactly to that spot. When labels would overlap,
    the extra ones show as a tick only.
    - **POTA** (SETUP > POTA spots, on by default): the public activator list from api.pota.app, read
      once a minute and right after a band change.
    - **Spot cluster** (SETUP > Spot cluster, off by default): VE7CC (DX cluster), RBN CW / RTTY
      skimmers, RBN digital (FT8 / FT4), or a custom `host:port` set on the web page. The display logs
      in with your callsign from jeSDR. Cluster spots stay 15 minutes, RBN spots 10.
    - Spots need the display's Wi-Fi to reach the internet. The web page shows the feed's status.
- **CW zero-beat**: in CW, the **ZERO** tile (CW page) shows how far the decoded signal is from your dial,
  and tapping it tunes onto the signal. Tapping the CW text strip under the waterfall does the same. If the
  CW decoder is off, the first tap turns it on.
- **TX guard**:
  - **SWR guard** (SETUP, default "stop above 3.0"): if the SWR stays over the limit for two readings while
    transmitting, the display stops the macro, drops PTT and shows a red notice in the status line. It
    watches every transmission, including ones you start on the radio.
  - **Band guard** (SETUP, default on): macros and ANSWER are refused when the signal would fall outside
    the band plan of your region, counting its width (e.g. 3 kHz above the dial for FT8). It uses the same
    simplified IARU plans as the band-plan strip; turn it off if your license allows more.
- **Heard me map**: a world map of the stations that received you in the last 30 minutes, from
  PSK Reporter (FT8, FT4, PSK and other digital modes), colored by signal report (green strong, amber,
  red weak), with your station marked. Open it with **MAP** on the macro screen, or the **HEARD** tile
  in digital modes. The footer names the farthest station; in portrait a list sorted by distance fills the
  space below the map. With the spot cluster set to an RBN feed, CW skimmers that heard you are listed
  with their dB. PSK Reporter asks clients to query no more than every 5 minutes, so **Update** respects
  that, and the map refreshes itself every 5 minutes while open.
- **Memories**: 24 channels (two pages of 12) of frequency, mode and name, kept on the display.
  Open them with **MEMORY** on the MORE page. Tap a memory to tune it (the mode follows). **STORE**, then
  a slot, saves the current frequency and mode and offers a name ("20m FT8" by default); **RENAME** and
  **DELETE** work the same way. The memory you are on has a green edge.
- **Spot list**: every POTA, cluster and RBN spot within 300 kHz of the dial, with its frequency, call
  (green POTA, blue cluster, gray RBN), mode, park or signal report, and age. **SPOTS** on the MORE page
  opens it; the tile shows how many spots there are. Sort by frequency or newest first. Tapping a row
  tunes to it and sets the mode when the spot names one (CW, SSB as LSB/USB by band, FT8, FT4, AM).
- **Over-the-air updates**: about a minute after Wi-Fi connects, the display checks the web flasher
  site for a newer release, and a green **UPDATE** badge appears in the status line when there is one.
  Install it from SETUP > Firmware (tap to check, tap twice to install) or from the web page. The display
  downloads its own `jesdr-cyd-<board>-ota.bin`, shows the progress, and restarts. Settings, memories and
  the calibration are kept. Builds from the Arduino IDE update over USB only.
  The classic ESP32 boards (no PSRAM) don't have room for a secure connection beside the
  waterfall, so tapping Firmware restarts them into a short update mode that checks (or installs)
  and then restarts normally, opening SETUP with the result. They don't check by themselves, and
  they fetch POTA spots and PSK Reporter reports over plain HTTP.
- **Split from a spot**: when a cluster spot says where the DX listens ("UP 2", "DN 1", "QSX 14027.5",
  "LSN 14.195"), tapping it on the spectrum or in the spot list tunes to the DX and turns split on
  with the transmitter on the listening frequency. The status line shows `SPLIT +2.0` (kHz), those
  spots are amber in the spot list, and the band guard checks the transmit frequency. Tapping a spot
  without a split turns off a split that a spot turned on. Split goes over rigctld (`S`, `I`), or
  over TCI when rigctld doesn't take the split frequency.
- **Tuning knob**: a rotary encoder such as a KY-040 on spare GPIOs. Turn to tune by the current step
  (a fast spin takes bigger strides), or to adjust the control whose panel is open. Press for the
  next step (10 Hz, 100 Hz, 1 kHz, 10 kHz), hold for LOCK. Turn it on in SETUP > Tuning knob. Pins
  are set on the web page; the 2.8" CYDs and the JC2432W328C default to A = GPIO 35 and B = 22 (both
  on connector P3) and button = 27 (CN1), with 3.3 V and GND from either connector. On the ESP32-32E,
  GPIO 22 also drives the red LED, which goes dark while the knob uses it. The display refuses
  pins its screen or touch use. GPIO 34-39 have no pull-up, so an encoder on them needs its own
  (KY-040 modules have them on A and B). If one click moves several steps, lower "Steps per click".
- **Radio audio and PTT (M5Stack Tab5)**: the Tab5 plays the radio's receive audio on its speaker
  or headphone jack and transmits from its microphones, using jeSDR's web interface the same way the
  browser's speaker button and "This device's mic" do. It's on from the start; SETUP > Speaker (or
  the web page, with the speaker volume) turns it off and on. A **PTT** button appears beside MODE: hold it to talk, let go
  to receive. It works in the voice modes only (jeSDR's rule), and the band guard and SWR guard
  apply. Letting go, the display losing Wi-Fi, or the audio stopping for 1.5 s un-keys the radio.
  The audio is 16 kHz, after the radio's noise reduction and EQ; WEBTXLVL on the radio sets the
  microphone level. The display connects to `https://<radio>:8443` (UI_TLS_PORT), or to port 8080
  when HTTPS is off. If WEBPASS is on, enter jeSDR's web password on the display's web page.
  While radio audio is on, the **VOL** tile reads **SPKR** and sets the Tab5's own speaker volume
  (the same setting as SETUP > Speaker volume) instead of jeSDR's.
- **Battery (M5Stack Tab5)**: the status line shows the Tab5's battery (`BAT 78%`, `CHG` while
  charging; amber below 30%, red below 15%). Tap it for the Power page: voltage and current, and
  Power off / Restart buttons (power off works on battery; USB power keeps the Tab5 on). A Tab5
  without a battery shows no badge. The method is SteffenLav's qmx-panadapter's.
- **Wi-Fi that stops answering**: now and then the Wi-Fi radio takes a connect and then says
  nothing at all. After 60 s of that the display connects again, up to 3 times; if the radio still
  says nothing, the status line reads "WI-FI STUCK: RESTART". (Also from qmx-panadapter.)
- **Supply voltage and current**: when the radio has the INA260 power monitor that jeSDR supports,
  the status line shows its readings, e.g. `13.8V 2.1A`, updated every 2 seconds (from jeSDR's
  `status` command on the console port). It turns amber below 12.2 V and red below 11.5 V; jeSDR's
  own battery settings still decide when the radio warns or shuts down. Without an INA260 nothing
  is shown.
- **Conditions**: tap the clock. A world map shows day, night and the grayline (worked out on the
  display from the time, no download), with the sun and your station. Beside it are the solar flux,
  sunspots, A and K indices, X-ray class and noise, and day and night ratings for four band groups,
  from [hamqsl.com](https://www.hamqsl.com/solar.html) (N0NBH) every 30 minutes. The heading over the
  ratings says whether it's daylight, grayline or dark at your grid square. The status line shows
  `SFI 162 K2` when there's room (amber from K3, red from K5). Turn it off with SETUP > Solar data.
  The heard map has the same day and night shading.
- **Brightness, dimming and night theme**: SETUP > Brightness sets the backlight (100, 75, 50 or 25%),
  and Dim after (1 to 30 minutes) turns it right down when nobody touches the screen. The first touch
  only wakes it, and transmitting wakes it too. SETUP > Night theme turns the whole display red to keep
  your night vision. The CrowPanel's backlight stays at full.
- **RGB LED**: blue = no link, green = linked, red = the radio is transmitting.

### Operator controls
Tap **PAGE** to move between pages of four controls. In CW and CWR, a CW page replaces VFO
and comes second. Every mode ends with a **MORE** page: MEMORY · SPOTS · **LOG**, plus HEARD or MACRO.
The FT8 tile only appears in FT8, FT4 and FT2 (in the other data modes AGC takes its place), CESSB
only in USB and LSB, and there is no MACRO tile in RADE (FreeDV).

| Page | Controls |
|---|---|
| Mode | Pages |
|---|---|
| Voice (USB/LSB/AM/FM) | RX: VOL · IF GAIN · AGC · FILTER, DSP: NR · NB · NOTCH · SQL, TX: DRIVE · MIC · COMP · CESSB, VFO: SPLIT · RIT · XIT · MON, MORE: MEMORY · SPOTS · LOG · **MACRO** |
| CW / CWR | RX: **MACRO** · VOL · IF GAIN · FILTER, CW: CW DEC · WPM · RIT · MON, DSP: NR · NB · NOTCH · AGC, TX: DRIVE · COMP · XIT · SPLIT, MORE: MEMORY · SPOTS · HEARD · LOG |
| Digital (FT8, RTTY, PSK...) | RX: FT8 · VOL · IF GAIN · FILTER, DSP, TX: HEARD · DRIVE · COMP · MON, VFO: SPLIT · RIT · XIT · AGC, MORE: MEMORY · SPOTS · LOG · MACRO |

What a tap does depends on the control:
- **MACRO**: opens the full-screen macros for the current mode (see Macros below).
- **LOG**: opens jeSDR's logbook on a new contact (see Logbook below). On the Tab5, LOG is in the
  bottom row and this tile is **CONDITIONS** (solar flux; opens the Conditions page).
- **FTx DECODES** (FTx on the smaller boards): opens the FT8/FT4/FT2 decode list. The tile shows the number of decodes and turns green when new ones arrive.
- **CW DEC**: turns the CW decoder on or off. While it is on, the tile shows the decoded speed.
- **On/off controls** (NB, NOTCH, SPLIT, CESSB): a tap toggles them. The tile turns green
  (or amber for SPLIT) when on. CESSB (controlled-envelope SSB, for more average power on USB and
  LSB) is switched through jeSDR's console.
- **NR, COMP, MON**: each tap raises the noise reduction, the speech compressor or the TX monitor
  level one step, 1 to 10, then back to OFF. The tile shows the level, green while it's on.
- **Cycling controls**: AGC steps through FAST → MED → SLOW → OFF. FILTER steps through bandwidth
  presets for the current mode.
- **Levels** (VOL, IF GAIN, SQL, DRIVE, MIC, WPM). IF GAIN is read and set through jeSDR's console (`IF`, 0-100), the others through Hamlib: a tap opens an adjust panel over the waterfall.
  Use − / + (hold to repeat), or tap or drag the bar.
- **RIT / XIT**: the panel adjusts the offset in 10 Hz steps (±2 kHz). It also has ON/OFF and CLR.
- The panel closes with X, by tapping the tile again, or after 8 seconds untouched.

**How the controls reach jeSDR.** Most go through Hamlib rigctld. On connect, the display asks jeSDR
for its supported controls (`L ?` / `U ?`), and anything jeSDR doesn't offer shows **n/a**.
RIT, XIT, NOTCH and split status go through TCI, which stays connected even with the waterfall turned off.
The display reads values back from the radio, so changes made on the radio's own screen show up here.

## Macros (transmit)
**Macros transmit.** Everything else on the display only changes settings or reads the radio. The
macros screen, and **ANSWER** in the FT8 decode list, key the radio through jeSDR. **STOP** (red, top
right) is always on screen. It sends the mode's stop command followed by `rx`. jeSDR's own transmit
timeout still applies.

Tap the **MACRO** tile. The screen fills with the macros for the current mode:

| Mode | Buttons | Sent to jeSDR as |
|---|---|---|
| CW, CWR | your CW macros CWM1–8 (CQ, ANS, RPT, TU, QRZ, AGN, GRID, MYCALL by default) | `cwtext <text>`, at the keyer speed |
| RTTY, PSK, JTTY | your RTTY/PSK macros RTM1–8 (CQ, ANS, RPT, TU, QRZ, AGN, TEST, EXCH) | `rtty send` / `psk send` / `jtty send <text>` |
| FT8, FT4, FT2 | CQ, HALT, HUNT on/off, DECODES, plus four editable macros M1–M4 | `ft8 cq`, `ft8 halt`, `ft8 hunt on/off`; M1–M4 as `ft8 text <text>` |
| USB, LSB, AM, FM | voice keyer messages 1–8 | `vk play N` |
| JS8 | TYPE only | `js8 send <text>` |

**Where the macros come from:** the display reads your macro texts from the radio each time you open
the screen, so edits made in jeSDR show up here. Until it has read them, it shows built-in defaults.

**CALL and RST:** in CW and the text modes, the **CALL** and **RST** fields at the top fill in `{CALL}`
and `{RST}`. `{MYCALL}` and `{MYGRID}` come from jeSDR's station settings. A macro whose variable is
empty isn't sent, and the status line says which variable is missing.

**FT macros M1–M4:** these fill the bottom row in FT8, FT4 and FT2, and send their text as FT free text.
- **Format:** each macro is written as `LABEL|text`, e.g. `TNX|TNX 73 GL`. `{MYCALL}` and `{MYGRID}` are
  filled in from jeSDR.
- **Defaults:** TNX 73 GL, QRZ {MYCALL}, QRT 73 and TEST {MYCALL}.
- **Length:** FT free text carries at most 13 characters.
- **Editing on the display:** tap **EDIT** (bottom left, where TYPE is in other modes), tap a macro and change
  it on the keyboard, then tap **DONE**.
- **Editing on the web page:** the same four macros are in the settings section.
- **Storage:** macros are saved on the display and survive restarts.

**Bottom row:**
- **TYPE** sends free text in CW, RTTY, PSK, JTTY or JS8. In FT modes, the same button is **EDIT**.
- The status line shows what was sent last.

**FT8 decode list:** tap a decode to select it. The buttons at the bottom change to **ANSWER**, **HALT** and
**CANCEL**. ANSWER makes jeSDR call that station, in the same way clicking a decode in GridTracker does.

## Logbook
The display reads and writes jeSDR's own logbook (the ADIF log on the radio), over jeSDR's web
interface. Nothing is stored on the display. If jeSDR has a web password (WEBPASS), enter it on the
display's web page so the display can sign in.

- **Log a contact**: tap the **LOG** tile. Fill in the call, reports sent and received, grid, name, QTH,
  a comment and a POTA park, then **LOG IT**. The frequency and mode come from the radio, and jeSDR
  adds the date, time (UTC), band and your own call and grid. The form empties for the next contact.
  When the macro screen has a {CALL} filled in, the form starts with that call.
- **Worked before**: as soon as there is a call, the form shows whether it is in the log, how many
  times, on which bands and modes, and when last. The FT8 decode list and the spot list mark calls you
  haven't worked (**NEW**, amber) or haven't worked on this band (**NEW BAND**, blue). On the smaller
  screens the mark is a colored bar at the left of the line.
- **From a decode**: tap a decode, then **LOG**: the form opens with that station's call, grid and the
  report you'd send (its SNR).
- **From a spot**: on the Tab5, each spot has a **LOG** button. On the other boards, tap **LOG** at the
  bottom of the spot list, then the spot. A POTA spot fills in the park; if you aren't tuned to the spot,
  its frequency and mode are used.
- **FT8 contacts are logged by jeSDR**: when jeSDR's FT8 (CQ or ANSWER) completes a contact, jeSDR logs
  it itself. The display shows **Logged K1ABC** on the status line and in the decode list, and doesn't
  log it a second time.
- **Browse and search**: **Logbook** (Tab5) or **Book** on the form lists the log, newest first, a page at
  a time (NEWER / OLDER). **Search** / **Find** shows only the calls containing what you type; **Show
  all** / **All** clears it. Changes made in jeSDR's own browser screen show up here too.
- **Edit and delete**: tap a contact in the list to change it and **SAVE**. **DELETE** asks once more
  before it removes the contact from jeSDR's log.

The display connects to jeSDR's web interface (HTTPS on port 8443, else HTTP on 8080) only while you use
the logbook, and closes the connection again after a while. In FT8, FT4 and FT2 it stays connected to hear
jeSDR's "logged" notices (on boards without PSRAM only over HTTP, so the spot feeds keep their room).

## Decoders

### FT8 / FT4 / FT2: decode list
jeSDR decodes FT8, FT4 and FT2 on the radio, but only while the radio is in that mode. The display
shows those decodes. It doesn't decode them itself.

1. Tap the **FTx DECODES** tile (**FTx** on the smaller boards) to open the decode list.
2. Tap **FT8**, **FT4** or **FT2** along the bottom of the list. This puts the radio in that mode through
   jeSDR's console. You can also choose the mode from the MODE sheet.
3. Decodes appear at the end of each period (15 s for FT8, 7.5 s for FT4).

**Decode feed:** jeSDR sends decodes to the addresses in its `WSJTX_UDP` setting. The display adds itself
to that list the first time it reaches the console (`AUTO_WSJTX_FEED 1` in `config.h`). It only appends,
so destinations you already use, such as GridTracker or JTAlert, stay in place. To do it by hand instead,
set `AUTO_WSJTX_FEED 0` and add `<display-ip>:2237` under jeSDR's **More → Logging programs**. When
the list is empty, it shows the address and whether the feed is registered.

| Column | Meaning |
|---|---|
| time | UTC time of the period |
| SNR | signal-to-noise, dB |
| DT | time offset, seconds (landscape only) |
| DF | audio offset, Hz |
| mode | FT8 or FT4 (landscape, 400 px and wider screens) |
| message | the decoded text |
| distance, bearing | from your grid to the sending station, right-aligned (blue) |

- **Order:** newest decodes are at the top. Thin lines separate the periods.
- **Colors:** CQ calls are green, and low-confidence decodes are gray.
- **Buttons:** **Clear** empties the list, **Close** returns to the main screen.
- **Capacity:** the list keeps the last 40 decodes.
- **Distance and bearing:** worked out from your grid (jeSDR's MYGRID) and the grid in the message. The
  display remembers each station's grid from its CQ or reply, so later messages from that station show
  it too. On narrow screens only the distance is shown, and only when the line has room.
- **Frequency:** jeSDR's *Tune to mode frequency* option moves to the band's FT8/FT4 frequency when the
  mode changes. With it off, set the frequency yourself, e.g. FREQ → `14.074` MHz.
- **Clock:** FT8 and FT4 need the radio's clock right to within about a second.
- **Multicast:** if jeSDR sends to a multicast group, set `WSJTX_MULTICAST` in `config.h`.
- **Filter:** in jeSDR's own data modes, the FILTER tile shows n/a, because the decoder owns the filter.

**About the console:** jeSDR's console accepts one connection at a time. The display opens it for a
moment about every 2 seconds to read the mode. If you're using `telnet <radio> 8081` yourself, the
display simply waits and tries again, and your session isn't affected.

### CW: on-display decoder
jeSDR's CW decoder has no network feed, so the display decodes CW itself from the TCI IQ stream.
1. Switch to CW or CWR. The CW page appears second in the control row.
2. Tap **CW DEC**.

How it behaves:
- **Text strip:** a strip along the bottom of the waterfall shows the decoded text and the measured speed.
- **Which signal:** it follows the strongest tone in the receive passband. An amber marker on the
  spectrum shows that tone. If the passband holds no clear signal, it searches ±1 kHz around the dial.
- **Stays put:** it sticks with the signal it's on, and only switches when that signal fades well below a new one.
- **Speed:** it adapts to the sender automatically, from about 8 to 50 WPM. The first character
  or two may be wrong while it settles.
- **Waterfall off:** the decoder still works. The IQ stream keeps running for it, and the text then
  appears under the signal-strength view.

Limits: it does best on clean, steady signals with at least ~10 dB SNR. Deep fading, heavy QRM,
very irregular hand-sending and stations sitting on top of each other will cause errors. jeSDR's
own decoder on the radio's screen is the better choice for difficult signals.

## Screenshots
Screenshots read the pixels back from the display itself, so you get exactly what's on the screen,
in whatever rotation it is.

Open `http://<display-ip>/` on any phone or PC on the same network. SETUP shows the display's IP address
in its title bar.
- **Get screen** captures what the display shows at that moment. Nothing is captured until you press it.
- **Save PNG** downloads the capture as a PNG file.
- `http://<display-ip>/screen.bmp` returns a single image, handy for scripts.

The same page also has the **settings** (see "Web settings" below).

USB serial runs at **921600** baud (`SERIAL_BAUD` in `config.h`). Set your serial monitor to match.
PlatformIO's monitor already does.

If screenshots come out black or garbled, the board can't read back from its display. This can
happen on some two-port boards with an ST7789 panel. Live updates on the glass are unaffected.

## Web settings
Everything on the SETUP screen can also be changed from the web page at `http://<display-ip>/`:
- **Wi-Fi:** the network (with a **Scan** button), password and "open network".
- **Radio:** the radio's IP address.
- **Display:** rotation and color inversion.
- **FT macros:** M1–M4 for FT8, FT4 and FT2.
- **Waterfall:** on/off, span and Flip IQ.
- **Backup:** **Download settings** saves everything the display keeps (Wi-Fi, calibration, memories,
  macros and every setting) to a text file; **Restore from file** loads one back and restarts. The file
  holds your Wi-Fi password. From a different board type the touch calibration and knob pins are left
  out. Use it before erasing the display, or to set up a second one.
- **Firmware:** the installed version, **Check for update** and **Install update**.
- **Calibrate touch:** starts the calibration on the display itself; follow the targets there.
- **Reset all settings:** asks for confirmation first.

The password is never shown. Leave its box empty to keep the current one.

**Network changes:** after you save a new network, password or radio IP, the display reconnects. If you
moved it to another network, find its new address on its SETUP screen.

**Password protection:** the page has no password by default, so anyone on your network can open it.
Set `WEB_PASSWORD` in `config.h` to require a login (user `admin`). `SCREEN_WEB 0` turns the page off.

## SETUP screen
SETUP has five pages of six rows (fewer on the 7" CrowPanel and the Freenove 3.5", which have no color options). The Tab5 has its own SETUP (see [M5Stack Tab5](#m5stack-tab5)). **More** moves to the next page and **Back** returns to the first, and the title bar
also shows the display's IP address once it's connected.

| Row | What it does |
|---|---|
| Wi-Fi network | Scans and lists nearby networks. Tap one and enter the password on the on-screen keyboard. "Other network..." is for hidden networks |
| Password | Changes the Wi-Fi password |
| Radio IP | The sBitx's IP address, typed on the keyboard |
| My call | Your call sign: jeSDR's own MYCALL setting, which the log, the macros, FT8 and the cluster use. Typed on the keyboard; the display sends it to jeSDR |
| My grid | Your grid square (4 or 6 characters, e.g. EN52 or EN52wa): jeSDR's MYGRID, used for distances, the band plan region, FT8 and the log |
| Rotation | Landscape → Landscape flip → Portrait → Portrait flip. Takes effect immediately |
| Calibrate touch | Four-point touch calibration, followed by a draw test |
| Invert colors | For panels that show inverted colors (SPI panels only) |
| Swap red/blue | For panels whose red and blue come out swapped (SPI panels only) |
| Waterfall | Turns the TCI IQ stream on or off. TCI stays connected for RIT, XIT and notch |
| Span | 48 / 24 / 12 / 6 kHz across the screen |
| Flip IQ | Mirrors the spectrum, in case it comes out reversed |
| Peak hold | Off / 1 / 2 / 3 / 5 seconds |
| WF black level | -6 to +9 dB: higher makes the waterfall background darker |
| WF contrast | Low / Normal / High / Max: higher reaches full color with weaker signals |
| Band plan | Off / Auto (region from your grid) / IARU Region 1, 2 or 3 |
| Distance | Kilometers or miles in the FT8 decode list |
| POTA spots | On / Off: POTA activators on the spectrum |
| Spot cluster | Off / VE7CC / RBN CW / RBN digital / Custom (host on the web page) |
| SWR guard | Off / stop above 2.0, 2.5 or 3.0 |
| Band guard | On / Off: refuse macros outside the band plan |
| Brightness | 100 / 75 / 50 / 25% |
| Dim after | Never, 1, 2, 5, 10 or 30 minutes without a touch |
| Night theme | On / Off: red display for night use |
| Solar data | On / Off: hamqsl.com conditions (tap the clock) |
| Tuning knob | On / Off (pins on the web page) |
| Firmware | Shows the version; tap to check for an update, tap twice to install one |
| Reset settings | Tap twice: clears everything saved, including the calibration, and restarts |

Settings and calibration are saved in flash and survive power cycles and firmware updates.

### Touch calibration
Calibration works in any rotation, and it handles panels whose touch axes are mirrored or swapped.
1. Open **SETUP > Calibrate touch**.
2. A target appears near each of the four corners in turn. Press the center of each with a stylus
   until the target moves on.
3. A touch test screen follows. Draw on it, and the dots should land right under the stylus.
   **Redo** repeats the calibration, **Done** returns to SETUP.

If the readings are inconsistent, the display says so and starts over.

**If touch is too far off to reach SETUP:** power up while holding a finger on the screen.
- **Tap** during the jeSDR splash: resets the rotation to landscape and opens SETUP.
- **Hold for 3 seconds**: the splash says "release to start calibration", and calibration starts
  when you let go.

## Install

### Web flasher (no tools needed)
Open **https://drexjj.github.io/jeSDR-Companion-Display-CYD/** in Chrome or Edge, choose your board,
connect the display by USB and press **Install firmware**. On first boot the display opens SETUP,
where you set Wi-Fi and the radio's IP address.

### Firmware files
Every release on the [Releases page](https://github.com/drexjj/jeSDR-Companion-Display-CYD/releases)
has one merged image per board, `jesdr-cyd-<board>.bin`. Each one flashes at address `0x0`:
```
esptool --chip esp32 write-flash 0x0 jesdr-cyd-esp32-32e.bin
```
(use `--chip esp32s3` or `--chip esp32p4` for those boards), or with Espressif's browser tool at
https://espressif.github.io/esptool-js/ (address `0x0`).

`jesdr-cyd-<board>.bin` is a full image: it also overwrites the saved settings (Wi-Fi, calibration,
memories). To update and keep them, flash only the app, `jesdr-cyd-<board>-ota.bin`, at `0x10000`
(the web flasher does this for you unless you tick "Erase device"). Never flash the `-ota.bin` at `0x0`.

### Updating from a version without over-the-air updates
The ESP32 boards (everything except the Freenove S3, CrowPanel and Tab5) switched to a flash layout with
two app slots. Update them once more by USB with the web flasher; after that they can update themselves.
Your settings stay unless you choose to erase the device.

## Build from source

### PlatformIO (recommended)
1. Open this folder in VS Code with the PlatformIO extension.
2. Pick your board's environment in the status bar (the names are in the tables under
   [Supported boards](#supported-boards)), then **Upload**.

   The first build downloads the pioarduino platform (Arduino core for ESP32 3.3) and LovyanGFX.
   You can also run `pio run -e cyd -t upload`, using your board's environment. Every build also writes
   `.pio/build/<env>/merged.bin`, a single image for address 0x0.

### Arduino IDE
1. Install the **esp32** boards package by Espressif, version **3.x** (3.3 or newer), plus the libraries
   **LovyanGFX** (lovyan03) and **XPT2046_Touchscreen** (Paul Stoffregen). For the M5Stack Tab5 install
   **M5Unified** and **M5GFX** (M5Stack, 0.3.1 or newer) instead.
2. Uncomment your board in `jesdr_cyd/config.h`.
3. Choose the board type: "ESP32 Dev Module" (ESP32 boards; Partition Scheme "Minimal SPIFFS (1.9MB APP with OTA)"),
   "ESP32S3 Dev Module" with OPI PSRAM and 16 MB flash (Freenove S3, CrowPanel), or "M5Stack Tab5".
   On the Freenove S3 boards also set "USB CDC On Boot: Enabled". Then upload.

### Automatic builds and the web flasher (GitHub Actions)
`.github/workflows/build.yml` builds every board on every push, and updates the web flasher on
GitHub Pages.

| What you push | What happens |
|---|---|
| Push to `main` | The flasher is updated with version `dev-<commit>` |
| A tag like `v1.0.0` | The flasher shows version `1.0.0`, and a GitHub release is created with one `.bin` file per board |
| A pull request | Built only, to check it compiles |

One-time setup: in the repository on GitHub, open **Settings → Pages → Build and deployment** and set
**Source** to **GitHub Actions**.

To publish a release:
```
git tag v1.0.0
git push origin v1.0.0
```

## Troubleshooting
| Symptom | Fix |
|---|---|
| Colors inverted | SETUP > Invert colors |
| Red and blue swapped | SETUP > Swap red/blue |
| Taps land in the wrong place | SETUP > Calibrate touch, or hold the screen for 3 s at power-up |
| Garbled or blank picture on a two-port board | Use the `cyd2usb-st7789` environment, or add `#define PANEL_ST7789` in the Arduino IDE |
| Picture upside down | SETUP > Rotation (Landscape flip) |
| "Waiting for jeSDR" | Check Radio IP in SETUP. Test from a PC with `telnet <radio> 4532` and type `f` |
| FT8/FT4 grayed out in the MODE sheet | The display can't reach jeSDR's console on port 8081. Check that the console is on, and that nobody else is holding a telnet session open |
| No FT8 decodes | Make sure the radio is in FT8 (decode list buttons), check the radio's clock, and see the feed line in the empty list |
| "waterfall: waiting for TCI IQ" | TCI is off in jeSDR, or another TCI client is using it. Restart jeSDR after changing its settings |
| Signals appear on the wrong side of the dial | Turn on **Flip IQ** in SETUP. jeSDR's `TCI_IQINV` setting does the same thing on the radio's side |
| Serial monitor shows gibberish | Set it to 921600 baud (115200 on the AWOK, ESP32-S3 and Tab5 boards) |
| Waterfall stutters | Weak Wi-Fi. A 48 kHz IQ stream is about 3 Mbit/s. Move the display closer to the access point |

## Source layout
The firmware is one build unit: `jesdr_cyd/main.cpp` includes its parts in order, and `protos.h`
declares every function, so any part can call any other.
- `core/`: everything that isn't the screen: the rigctld, TCI and console links, the CW decoder,
  spots, PSK Reporter, WSJT-X UDP, macros, memories, settings, the web page, updates.
- `ui/`: the screen for every board but the Tab5 (`display_hal.h` drives the panels and touch).
- `ui_tab5/`: the M5Stack Tab5's own screen, at its full 1280x720, on M5Stack's M5Unified and
  M5GFX libraries (the `tab5` environment).
- `core/ui_api.h` lists the only things the core asks of a screen.

## Notes
- The display transmits only from the macros screen and ANSWER in the FT8 list. There is no PTT or TUNE control.
- The FT8 console verbs `cq`, `halt`, `hunt` and `text` are listed in jeSDR's command reference without their full syntax. If one of them does nothing, tell me what jeSDR's `help` prints for `ft8`.
- If a control shows n/a, jeSDR didn't list it. The serial monitor prints the lists jeSDR reported at connect.
- The waterfall centers on the receiver frequency that jeSDR reports over TCI (`dds`). If jeSDR
  doesn't report it, the waterfall assumes the IQ is centered on the dial. After a tune its history
  slides sideways by the change, following the dial that arrives in step with the IQ (TCI `vfo`),
  so signals stay in place on the band. The serial monitor shows the IQ rate every 10 s.
- The TCI link uses a small built-in WebSocket client. It runs on the ESP32's second core and
  handles the 16 KB IQ frames as a stream, so the touchscreen stays responsive.
