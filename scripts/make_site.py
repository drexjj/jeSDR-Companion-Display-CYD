#!/usr/bin/env python3
"""Build the web flasher site from compiled firmware.

    python scripts/make_site.py <version> <output-folder>

Copies web/ into the output folder and, for each board:
  - the app (firmware.bin) to firmware/jesdr-cyd-<env>-ota.bin, used both by the web
    flasher and by over-the-air updates from the display;
  - the bootloader, partition table and boot_app0 to firmware/parts/<env>-*.bin;
  - an ESP Web Tools manifest that writes those pieces at their own offsets, so the
    settings area (NVS, 0x9000) is left alone unless the user ticks "Erase device";
  - merged.bin to firmware/jesdr-cyd-<env>.bin for full installs with esptool (this one
    overwrites the settings).
plus firmware/version.json for the page and the update check.
"""
import datetime
import json
import os
import shutil
import sys

BOARDS = [   # env, label, ESP Web Tools chip family
    ("esp32-32e",        "2.8\" ESP32-32E module (E32R28T)", "ESP32"),
    ("esp32-32e-st7789", "2.8\" ESP32-32E module (E32R28T-1, ST7789)", "ESP32"),
    ("cyd",              "ESP32-2432S028R, single micro-USB", "ESP32"),
    ("cyd2usb",          "ESP32-2432S028R, micro-USB + USB-C (ILI9341)", "ESP32"),
    ("cyd2usb-st7789",   "ESP32-2432S028R, micro-USB + USB-C (ST7789)", "ESP32"),
    ("jc2432w328c",      "JC2432W328C 2.8\" capacitive", "ESP32"),
    ("cyd32c",           "ESP32-2432S032C 3.2\" capacitive", "ESP32"),
    ("fnk0103",          "Freenove FNK0103 3.2\"", "ESP32"),
    ("cyd35r",           "ESP32-3248S035R 3.5\" resistive", "ESP32"),
    ("cyd35c",           "ESP32-3248S035C 3.5\" capacitive", "ESP32"),
    ("awok",             "AWOK 2.4\"", "ESP32"),
    ("rlphantom",        "RL Phantom 2.4\" (ESP32-2432S024R)", "ESP32"),
    ("fnk0104b",         "Freenove ESP32-S3 Display 2.8\" (FNK0104B)", "ESP32-S3"),
    ("fnk0104n",         "Freenove ESP32-S3 Display 3.5\" (FNK0104N)", "ESP32-S3"),
    ("crowpanel7",       "Elecrow CrowPanel Advance 7.0\"", "ESP32-S3"),
    ("tab5",             "M5Stack Tab5", "ESP32-P4"),
]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    version, out = sys.argv[1], sys.argv[2]
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    if os.path.exists(out):
        shutil.rmtree(out)
    shutil.copytree(os.path.join(root, "web"), out)
    fw = os.path.join(out, "firmware")
    os.makedirs(fw, exist_ok=True)
    missing = []
    for env, label, chip in BOARDS:
        src = os.path.join(root, ".pio", "build", env, "merged.bin")
        if not os.path.isfile(src):
            missing.append(env)
            continue
        name = "jesdr-cyd-%s.bin" % env
        shutil.copyfile(src, os.path.join(fw, name))
        bdir = os.path.join(root, ".pio", "build", env)
        with open(os.path.join(bdir, "flash_parts.json")) as f:
            listing = json.load(f)
        os.makedirs(os.path.join(fw, "parts"), exist_ok=True)
        parts = []
        for p in listing:
            if p.get("app"):
                part = "jesdr-cyd-%s-ota.bin" % env
            else:
                base = os.path.basename(p["file"])
                part = "parts/%s-%s" % (env, base)
            shutil.copyfile(p["file"], os.path.join(fw, part))
            parts.append({"path": part, "offset": p["offset"]})
        manifest = {
            "name": "jeSDR Companion Display - " + label,
            "version": version,
            "new_install_prompt_erase": True,
            "builds": [{"chipFamily": chip, "parts": parts}],
        }
        with open(os.path.join(fw, "manifest-%s.json" % env), "w") as f:
            json.dump(manifest, f, indent=2)
        print("  %-16s %7d bytes" % (env, os.path.getsize(src)))
    if missing:
        sys.exit("Missing builds for: %s (run pio run first)" % ", ".join(missing))
    info = {
        "version": version,
        "built": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "boards": [{"env": e, "label": l, "chip": c} for e, l, c in BOARDS],
    }
    with open(os.path.join(fw, "version.json"), "w") as f:
        json.dump(info, f, indent=2)
    print("Site written to", out)


if __name__ == "__main__":
    main()
