"""Real portable UI regression; no desktop, device or stale runner required."""
import os
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[2]
env = dict(os.environ)
for key in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
    env.pop(key, None)
env.update(HARMONY_DESKTOP_RECOVERY="0", MAKEFLAGS="-j1", JOBS="1", ZIRAN_ROOT=str(root))


def run(*arguments):
    subprocess.run(arguments, cwd=root, env=env, check=True, timeout=240)


run("make", "-s", "-j1", "build/ziran-compile")
run("make", "-s", "-j1", "-f", "tests/ui/frame_refresh.mk", "build/frame-refresh-native")
run("build/ziran-compile", "build", "tests/ui/frame_refresh.tsx", "-o", "build/frame-refresh.zx")
run("build/frame-refresh-native", "build/frame-refresh.zx")
