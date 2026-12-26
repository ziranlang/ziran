#!/usr/bin/env python3
"""Focused shared GPU tests on a private EGL display; no device access."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def main():
    flags = subprocess.check_output(
        ["pkg-config", "--cflags", "--libs", "egl", "glesv2"], text=True).split()
    env = os.environ.copy()
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
        env.pop(name, None)
    env["HARMONY_DESKTOP_RECOVERY"] = "0"
    with tempfile.TemporaryDirectory(prefix="ziran-gpu-textures-") as work:
        for suite in ("texture", "desktop", "scene", "pictures"):
            binary = str(Path(work) / suite)
            desktop = suite == "desktop"
            if desktop:
                suite = "texture"
            sources = [f"tests/gpu_{suite}_test.c", "src/platform/gpu/renderer.c"]
            wraps = ["glTexImage2D"]
            if suite != "pictures":
                wraps.extend(["glDeleteTextures", "glBufferData"])
            if suite == "texture":
                wraps.append("glGetIntegerv")
            else:
                if suite == "scene":
                    wraps.extend(["glDrawArrays", "glScissor", "glUniform4fv", "qsort"])
                else:
                    sources.append("src/platform/gpu/pictures.c")
                sources.extend([
                    "src/platform/gpu/scene.c", "src/ui/glide.c", "src/platform/gpu/pace.c",
                    "src/platform/gpu/three_snapshot.c",
                    "src/ui/masks.c", "src/ui/css/border.c", "src/ui/css/gradient.c",
                    "src/ui/css/background.c", "src/ui/css/numeric.c",
                    "src/ui/css/syntax.c", "src/ui/css/color.c", "src/ui/scene3d.c",
                    "src/ui/scene3d_layout.c", "src/ui/scene3d_geometry.c",
                    "src/ui/scene3d_math.c", "src/ui/scene3d_color.c",
                    "tests/windows/gpu_scene_host.c"])
            subprocess.run([
                "cc", "-std=c99" if suite == "texture" else "-std=gnu11",
                "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc",
                *(["-DZIRAN_ANDROID_FRAME_TIMING=1"] if suite == "pictures" else []),
                *[f"-Wl,--wrap,{name}" for name in wraps], *sources,
                "-o", binary, *(["-DZIRAN_GL_CORE", "-lEGL", "-lGL"] if desktop else flags), "-lm"], cwd=ROOT, check=True)
            subprocess.run([ROOT / "tools/private-display", "-s",
                            "-screen 0 256x256x24 -nolisten tcp", binary],
                           cwd=ROOT, env=env, check=True, timeout=180)
        binary = str(Path(work) / "still")
        subprocess.run([
            "cc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc",
            "-Wl,--wrap,glGenRenderbuffers", "-Wl,--wrap,glReadPixels",
            "tests/gpu_still_test.c", "modules/three/surface.c",
            "modules/three/renderer.c", "-o", binary, *flags, "-lm"],
            cwd=ROOT, check=True)
        subprocess.run([ROOT / "tools/private-display", "-s",
                        "-screen 0 256x256x24 -nolisten tcp", binary],
                       cwd=ROOT, env=env, check=True, timeout=180)


if __name__ == "__main__":
    main()
