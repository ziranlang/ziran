#!/usr/bin/env python3
"""Build and exercise EGL window presentation on an isolated X server.

With --device the computer's own GPU must also draw the windows of a server that
shares no buffers. A computer that has none draws them on the processor.
"""

import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    flags = subprocess.check_output(
        ["pkg-config", "--cflags", "--libs", "egl", "glesv2", "x11"], text=True
    ).split()
    with tempfile.TemporaryDirectory(prefix="ziran-egl-") as temporary:
        executable = str(Path(temporary) / "x11-context")
        subprocess.run(
            [
                "cc", "-std=c99", "-D_POSIX_C_SOURCE=200809L", "-Wall", "-Wextra",
                "-Werror", "-Isrc", "tests/gpu-ui/x11-context.c",
                "src/platform/x11/gpu.c", "-pthread", "-o", executable, *flags,
            ], cwd=ROOT, check=True,
        )
        environment = os.environ.copy()
        for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
            environment.pop(name, None)
        environment["HARMONY_DESKTOP_RECOVERY"] = "0"
        subprocess.run(
            [ROOT / "tools/private-display", "-s", "-screen 0 128x128x24 -nolisten tcp", executable],
            cwd=ROOT, env=environment, check=True, timeout=60,
        )
        # 3 means that EGL listed no hardware.
        status = subprocess.run(
            [ROOT / "tools/private-display", "-s", "-screen 0 1200x700x24", executable, "240", "160", "60"],
            cwd=ROOT, env=environment, timeout=60,
        ).returncode
        if status and (status != 3 or "--device" in sys.argv):
            sys.exit(f"device pictures failed: {status}")


if __name__ == "__main__":
    main()
