#!/usr/bin/env python3
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
flags = subprocess.check_output(
    ["pkg-config", "--cflags", "--libs", "pangocairo", "xft", "fontconfig", "egl", "x11"], text=True
).split()
with tempfile.TemporaryDirectory(prefix="ziran-icons-") as temporary:
    executable = str(Path(temporary) / "icons")
    subprocess.run([
        "cc", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Isrc",
        "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
        "-fsanitize=address,undefined", "-g",
        "tests/gpu-ui/x11-icons.c", "src/platform/x11/gpu_text.c",
        "src/platform/x11/text.c", "src/platform/x11/text_field.c",
        "src/platform/gpu/scene.c", "src/ui/glide.c",
        "src/ui/masks.c", "src/ui/text_input.c", "src/ui/css/gradient.c",
        "src/ui/css/border.c", "src/ui/css/background.c", "-o", executable, *flags, "-lm",
    ], cwd=ROOT, check=True)
    subprocess.run([executable], cwd=ROOT, check=True, timeout=60)
