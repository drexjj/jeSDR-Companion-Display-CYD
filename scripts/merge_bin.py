# PlatformIO post-build step: merge bootloader, partition table, boot_app0 and the
# app into one image (.pio/build/<env>/merged.bin) that flashes at offset 0.
# The web flasher (ESP Web Tools) and esptool's "write_flash 0x0" both use it.
Import("env")  # noqa: F821  (provided by PlatformIO)
import os


def merge_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    out = os.path.join(build_dir, "merged.bin")
    esptool = os.path.join(env.PioPlatform().get_package_dir("tool-esptoolpy") or "", "esptool.py")
    parts = []
    for offset, image in env.get("FLASH_EXTRA_IMAGES", []):   # bootloader 0x1000, partitions 0x8000, boot_app0 0xe000
        parts += [offset, '"%s"' % env.subst(image)]
    parts += [env.subst("$ESP32_APP_OFFSET"), '"%s"' % env.subst("$BUILD_DIR/${PROGNAME}.bin")]
    cmd = " ".join([
        '"$PYTHONEXE"', '"%s"' % esptool,
        "--chip", env.BoardConfig().get("build.mcu", "esp32"),
        "merge_bin", "-o", '"%s"' % out,
        # keep the flash settings the bootloader was built with
        "--flash_mode", "keep", "--flash_freq", "keep", "--flash_size", "keep",
    ] + parts)
    print("Merging firmware into", out)
    if env.Execute(cmd):
        raise RuntimeError("esptool merge_bin failed")


env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", merge_bin)  # noqa: F821
