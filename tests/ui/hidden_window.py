#!/usr/bin/env python3
"""A hidden Linux window keeps running, draws nothing, and draws again once shown.

Usage: hidden_window.py PROGRAM, with PROGRAM built from hidden_window.tsx. Needs Xvfb.
"""
import os
import pathlib
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
PRIVATE = ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS")


def find(root, name):
    for child in root.query_tree().children:
        if child.get_wm_name() == name:
            return child
    return None


def check(program):
    from Xlib import display
    db = display.Display()
    with tempfile.TemporaryDirectory() as data:
        log = pathlib.Path(data, "log")
        with log.open("w") as out:
            run = subprocess.Popen(
                ["stdbuf", "-oL", program], stdout=out, stderr=out,
                env=dict(os.environ, XDG_DATA_HOME=data, ZIRAN_FRAME_TIMING="1"))
        try:
            def count():
                lines = log.read_text().splitlines()
                return (sum(x == "frame" for x in lines),
                        sum(x.startswith("ZX_FRAME") for x in lines))

            def measure():
                time.sleep(.5)
                before = count()
                time.sleep(1)
                return [b - a for a, b in zip(before, count())]

            deadline = time.monotonic() + 20
            window = None
            while not window or not count()[1]:
                assert time.monotonic() < deadline, "no window"
                time.sleep(.1)
                window = find(db.screen().root, "Hidden window")
            frames, drawn = measure()
            assert frames > 5 and drawn > 5, (frames, drawn)
            window.unmap()
            db.sync()
            frames, drawn = measure()
            assert frames > 5 and drawn == 0, (frames, drawn)
            window.map()
            db.sync()
            frames, drawn = measure()
            assert frames > 5 and drawn > 5, (frames, drawn)
        finally:
            run.kill()
            run.wait()
    print("hidden window: ok")


if __name__ == "__main__":
    if len(sys.argv) == 2:
        env = {k: v for k, v in os.environ.items() if k not in PRIVATE}
        env["HARMONY_DESKTOP_RECOVERY"] = "0"
        subprocess.run([ROOT / "tools/private-display", sys.executable, __file__,
                        os.path.abspath(sys.argv[1]), "--private"], check=True, env=env)
    else:
        check(sys.argv[1])
