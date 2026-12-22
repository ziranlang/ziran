#!/usr/bin/env python3
"""Android paints a button's face once: a half-transparent black button is mid gray.

Usage: button-face.py SERIAL APK, with APK built from button-face.tsx for
org.ziranlang.buttonface. Needs ImageMagick. The app is removed afterwards.
"""
import subprocess
import sys
import time

APP = "org.ziranlang.buttonface"


def main(serial, apk):
    adb = ["adb", "-s", serial]
    subprocess.run([*adb, "install", "-r", apk], check=True, stdout=subprocess.DEVNULL)
    try:
        subprocess.run([*adb, "shell", "am", "start", "-W", "-n",
                        APP + "/com.ziran.app.ZxActivity"],
                       check=True, stdout=subprocess.DEVNULL)
        density = int(subprocess.check_output(
            [*adb, "shell", "wm", "density"], text=True).split()[-1]) / 160
        deadline = time.monotonic() + 20
        while True:
            time.sleep(1)
            shot = subprocess.check_output([*adb, "exec-out", "screencap", "-p"])
            # A strip through the left end of the button, clear of its label.
            column = subprocess.check_output(
                ["convert", "png:-", "-alpha", "off", "-crop",
                 f"1x{round(140 * density)}+{round(30 * density)}+0", "-depth", "8",
                 "gray:-"], input=shot)
            body = column[round(50 * density):]
            face = [value for value in body if 40 < value < 200]
            if face or time.monotonic() > deadline:
                break
        assert face, "the button was not drawn"
        gray = sorted(face)[len(face) // 2]
        assert 124 <= gray <= 131, f"face is gray {gray}, expected 127 (63 is painted twice)"
    finally:
        subprocess.run([*adb, "uninstall", APP], stdout=subprocess.DEVNULL)
    print("button face: ok")


if __name__ == "__main__":
    main(*sys.argv[1:])
