# PlatformIO post-build step: merge bootloader, partition table, boot_app0 and the
# app into one image (.pio/build/<env>/merged.bin) that flashes at offset 0.
# merged.bin is for a full install with esptool ("write-flash 0x0"). The gaps between the
# pieces are filled with 0xFF, which includes the settings (NVS) area, so it wipes settings.
# The web flasher therefore writes the pieces one by one at their own offsets instead:
# this script also lists them in .pio/build/<env>/flash_parts.json for scripts/make_site.py.
Import("env")  # noqa: F821  (provided by PlatformIO)
import json
import os


def merge_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    out = os.path.join(build_dir, "merged.bin")
    esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy") or "", "esptool.py")
    parts = []
    listing = []
    for offset, image in env.get("FLASH_EXTRA_IMAGES", []):   # bootloader, partitions, boot_app0
        parts += [str(offset), '"%s"' % env.subst(image)]
        listing.append({"offset": int(str(env.subst(offset)), 0), "file": env.subst(image)})
    app_off = env.subst("$ESP32_APP_OFFSET") or "0x10000"
    parts += [app_off, '"%s"' % env.subst("$BUILD_DIR/${PROGNAME}.bin")]
    listing.append({"offset": int(app_off, 0), "file": env.subst("$BUILD_DIR/${PROGNAME}.bin"), "app": True})
    with open(os.path.join(build_dir, "flash_parts.json"), "w") as f:
        json.dump(listing, f, indent=2)
    cmd = " ".join([
        '"$PYTHONEXE"', '"%s"' % esptool,
        "--chip", env.BoardConfig().get("build.mcu", "esp32"),
        "merge-bin", "-o", '"%s"' % out,
        # keep the flash settings the bootloader was built with
        "--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "keep",
    ] + parts)
    print("Merging firmware into", out)
    if env.Execute(cmd):
        raise RuntimeError("esptool merge-bin failed")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)  # noqa: F821
