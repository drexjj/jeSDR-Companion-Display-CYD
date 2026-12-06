#!/usr/bin/env python3
"""Build the web flasher site from compiled firmware.

    python scripts/make_site.py <version> <output-folder>

Copies web/ into the output folder, copies each board's .pio/build/<env>/merged.bin
to firmware/jesdr-cyd-<env>.bin and writes an ESP Web Tools manifest per board,
plus firmware/version.json for the page.
"""
import datetime
import json
import os
import shutil
import sys

BOARDS = [
    ("esp32-32e",      "2.8\" ESP32-32E module (E32R28T)"),
    ("esp32-32e-st7789", "2.8\" ESP32-32E module (E32R28T-1, ST7789)"),
    ("cyd",            "ESP32-2432S028R, single micro-USB"),
    ("cyd2usb",        "ESP32-2432S028R, micro-USB + USB-C (ILI9341)"),
    ("cyd2usb-st7789", "ESP32-2432S028R, micro-USB + USB-C (ST7789)"),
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
    for env, label in BOARDS:
        src = os.path.join(root, ".pio", "build", env, "merged.bin")
        if not os.path.isfile(src):
            missing.append(env)
            continue
        name = "jesdr-cyd-%s.bin" % env
        shutil.copyfile(src, os.path.join(fw, name))
        manifest = {
            "name": "jeSDR Companion Display - " + label,
            "version": version,
            "new_install_prompt_erase": True,
            "builds": [{"chipFamily": "ESP32", "parts": [{"path": name, "offset": 0}]}],
        }
        with open(os.path.join(fw, "manifest-%s.json" % env), "w") as f:
            json.dump(manifest, f, indent=2)
        print("  %-16s %7d bytes" % (env, os.path.getsize(src)))
    if missing:
        sys.exit("Missing builds for: %s (run pio run first)" % ", ".join(missing))
    info = {
        "version": version,
        "built": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%d %H:%M UTC"),
        "boards": [{"env": e, "label": l} for e, l in BOARDS],
    }
    with open(os.path.join(fw, "version.json"), "w") as f:
        json.dump(info, f, indent=2)
    print("Site written to", out)


if __name__ == "__main__":
    main()
