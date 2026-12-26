#!/usr/bin/env python3
"""Focused shared GPU tests on a private EGL display; no device access."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]

RENDERER = "src/platform/gpu/renderer.c"
SCENE = [
    RENDERER,
    "src/platform/gpu/scene.c", "src/ui/glide.c", "src/platform/gpu/pace.c",
    "src/platform/gpu/three_snapshot.c",
    "src/ui/masks.c", "src/ui/css/border.c", "src/ui/css/gradient.c",
    "src/ui/css/background.c", "src/ui/css/numeric.c",
    "src/ui/css/syntax.c", "src/ui/css/color.c", "src/ui/scene3d.c",
    "src/ui/scene3d_layout.c", "src/ui/scene3d_geometry.c",
    "src/ui/scene3d_math.c", "src/ui/scene3d_color.c",
    "tests/windows/gpu_scene_host.c",
]
TEXTURE_WRAPS = ["glTexImage2D", "glDeleteTextures", "glBufferData"]


def main():
    gles = subprocess.check_output(
        ["pkg-config", "--cflags", "--libs", "egl", "glesv2"], text=True).split()
    env = os.environ.copy()
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
        env.pop(name, None)
    env["HARMONY_DESKTOP_RECOVERY"] = "0"

    def check(suite, sources, wraps, *, standard="gnu11", flags=gles):
        binary = Path(work) / suite
        subprocess.run([
            "cc", f"-std={standard}", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc",
            *[f"-Wl,--wrap,{name}" for name in wraps], f"tests/gpu_{suite}_test.c",
            *sources, "-o", binary, *flags, "-lm",
        ], cwd=ROOT, check=True)
        subprocess.run([ROOT / "tools/private-display", "-s",
                        "-screen 0 256x256x24 -nolisten tcp", binary],
                       cwd=ROOT, env=env, check=True, timeout=180)

    with tempfile.TemporaryDirectory(prefix="ziran-gpu-textures-") as work:
        for flags in (gles, ["-DZIRAN_GL_CORE", "-lEGL", "-lGL"]):
            check("texture", [RENDERER], [*TEXTURE_WRAPS, "glGetIntegerv"],
                  standard="c99", flags=flags)
        check("scene", SCENE, [*TEXTURE_WRAPS, "glTexStorage2D", "glBufferSubData", "glDrawArrays", "glScissor", "glUniform4fv", "qsort"])
        check("pictures", [*SCENE, "src/platform/gpu/pictures.c"], ["glTexImage2D", "glTexStorage2D", "glGetError"],
              flags=["-DZIRAN_ANDROID_FRAME_TIMING=1", *gles])
        check("still", ["modules/three/surface.c", "modules/three/renderer.c"],
              ["glGenRenderbuffers", "glReadPixels"])


if __name__ == "__main__":
    main()
