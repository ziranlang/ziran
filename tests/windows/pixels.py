#!/usr/bin/env python3
"""Compare the shared GLES3 renderer's fixture-scene pixels across hosts.

tests/scene_pixels.c renders one deterministic scene through the shared
renderer on an EGL pbuffer and writes the frame as raw RGBA. This script
runs that fixture on the Linux host under an isolated X server (Mesa)
and on Windows against ANGLE, then compares the two frames: interior
pixels must match within a per-channel tolerance, and pixels beyond it
are bounded — they may only sit on antialiased edges (the two GL stacks
rasterize rounded corners and circle clips with different coverage) and
only up to a small fraction of the frame. The GL_RENDERER strings are
printed as the named environment difference. Wine results are
Wine-observed (ANGLE over Wine's D3D11), never real-Windows rendering.
The Linux leg also runs tests/gpu_scene_test.c, whose batching and
damage assertions stay X11-side (PE import thunks cannot carry ld's
symbol wrapping).
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]

FRAME = 128
TOLERANCE = 4
# Antialiased-edge slack: measured ~0.6% of the frame on the circle clip's
# arc when Mesa and ANGLE disagree on coverage; the bound leaves headroom
# while still catching shifted or reshaped geometry.
EDGE_BOUND = FRAME * FRAME // 100

# Sources for the pixel fixture: the shared renderer and the CPU raster
# paths it draws through (shadows, CSS boxes, gradients, 3D snapshots).
FIXTURE = "tests/windows/scene_pixels.c"
SOURCES = [
    FIXTURE,
    "src/platform/gpu/scene.c", "src/platform/gpu/pace.c", "src/ui/glide.c",
    "src/platform/gpu/renderer.c",
    "src/platform/gpu/three_snapshot.c",
    "src/ui/masks.c",
    "src/ui/css/border.c",
    "src/ui/css/gradient.c",
    "src/ui/css/background.c",
    "src/ui/css/numeric.c",
    "src/ui/css/syntax.c",
    "src/ui/css/color.c",
    "src/ui/scene3d.c",
    "src/ui/scene3d_layout.c",
    "src/ui/scene3d_geometry.c",
    "src/ui/scene3d_math.c",
    "src/ui/scene3d_color.c",
    "tests/windows/gpu_scene_host.c",
]


def clean_environment():
    environment = os.environ.copy()
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY",
                 "DBUS_SESSION_BUS_ADDRESS"):
        environment.pop(name, None)
    environment["HARMONY_DESKTOP_RECOVERY"] = "0"
    return environment


def xvfb_run(command):
    subprocess.run(
        [ROOT / "tools/private-display", "-s", f"-screen 0 {FRAME * 2}x{FRAME * 2}x24 -nolisten tcp"]
        + [str(part) for part in command],
        cwd=ROOT, env=clean_environment(), check=True, timeout=180)


def run_linux(work):
    """Baseline: the fixture and the scene test under Mesa EGL."""
    flags = subprocess.check_output(
        ["pkg-config", "--cflags", "--libs", "egl", "glesv2"], text=True).split()
    fixture = work / "scene-pixels-linux"
    subprocess.run(
        ["cc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc",
         *SOURCES, "-o", str(fixture), *flags, "-lm"],
        cwd=ROOT, check=True)
    xvfb_run([fixture, work / "linux.raw"])
    run_scene_test(work / "gpu-scene-linux", flags, ["tests/gpu_scene_test.c"])
    run_scene_test(work / "gpu-raster-linux", flags, [
        "tests/gpu_raster_test.c", "src/platform/gpu/raster.c",
        "-Wl,--wrap,gpu_renderer_draw", "-Wl,--wrap,gpu_renderer_viewport",
        "-Wl,--wrap,gpu_renderer_destroy"])
    run_scroll_test(work / "gpu-raster-scroll")


def run_scroll_test(test):
    """The CPU compositor's moved frames against whole redraws; no GPU or display."""
    subprocess.run(
        ["cc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc",
         "tests/gpu_raster_scroll_test.c", "src/platform/gpu/raster.c",
         "src/platform/gpu/scene.c", "src/platform/gpu/pace.c", "src/ui/glide.c",
         "src/platform/gpu/three_snapshot.c", "src/ui/masks.c", "src/ui/css/border.c",
         "src/ui/css/gradient.c", "src/ui/css/background.c", "src/ui/css/numeric.c",
         "src/ui/css/syntax.c", "src/ui/css/color.c", "src/ui/scene3d.c",
         "src/ui/scene3d_layout.c", "src/ui/scene3d_geometry.c",
         "src/ui/scene3d_math.c", "src/ui/scene3d_color.c",
         "tests/windows/gpu_scene_host.c", "-o", str(test), "-lm"],
        cwd=ROOT, check=True)
    subprocess.run([test], cwd=ROOT, check=True, timeout=180)


def run_scene_test(test, flags, sources):
    subprocess.run(
        ["cc", "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc",
         *[f"-Wl,--wrap,{name}" for name in ("glDrawArrays", "glBufferData", "glBufferSubData",
                                             "glTexImage2D", "glTexStorage2D", "glScissor", "glUniform4fv",
                                             "glDeleteTextures", "qsort")],
         *sources, "src/platform/gpu/scene.c", "src/platform/gpu/pace.c", "src/ui/glide.c",
         "src/platform/gpu/renderer.c", "src/platform/gpu/three_snapshot.c",
         "src/ui/masks.c", "src/ui/css/border.c", "src/ui/css/gradient.c",
         "src/ui/css/background.c", "src/ui/css/numeric.c",
         "src/ui/css/syntax.c", "src/ui/css/color.c", "src/ui/scene3d.c",
         "src/ui/scene3d_layout.c", "src/ui/scene3d_geometry.c",
         "src/ui/scene3d_math.c", "src/ui/scene3d_color.c",
         "tests/windows/gpu_scene_host.c", "-o", str(test), *flags, "-lm"],
        cwd=ROOT, check=True)
    xvfb_run([test])


def private_display(work):
    """Start a private Xvfb; return its DISPLAY name for the Wine run."""
    if not shutil.which("Xvfb"):
        raise SystemExit("Xvfb is required for the Wine pixel run")
    display = None
    for candidate in range(90, 140):
        if not Path(f"/tmp/.X{candidate}-lock").exists():
            display = candidate
            break
    if display is None:
        raise SystemExit("no free display number for the private Xvfb")
    log = (work / "xvfb.log").open("wb")
    server = subprocess.Popen(
        ["Xvfb", f":{display}", "-screen", "0",
         f"{FRAME * 2}x{FRAME * 2}x24", "-nolisten", "tcp"],
        stdout=log, stderr=log)
    log.close()
    socket = Path(f"/tmp/.X11-unix/X{display}")
    for _ in range(100):
        if socket.exists():
            return f":{display}", server
        if server.poll() is not None:
            raise SystemExit("the private Xvfb exited immediately")
        subprocess.run(["sleep", "0.1"], check=False)
    server.terminate()
    raise SystemExit("the private Xvfb never opened its socket")


def compare(linux, wine):
    """Compare frames: tolerance in flat interiors, bounded AA-edge slack.

    Mesa and ANGLE rasterize antialiased edges (rounded corners, the
    circle clip, glyph outlines) with different coverage, so pixels
    beyond TOLERANCE are accepted only when they touch a strong gradient
    in at least one frame — an antialiased edge — and only up to
    EDGE_BOUND of the frame. A mismatch in flat interior, or more edge
    slack than the bound (real geometry or placement differences), fails.
    """
    if linux is None:
        print("no Linux baseline in this run; frame not compared")
        return
    left = linux.read_bytes()
    right = wine.read_bytes()
    if len(left) != len(right):
        raise SystemExit(f"frame sizes differ: {len(left)} vs {len(right)}")
    worst = [0, 0, 0]
    deltas = []
    for i in range(0, len(left), 4):
        per_channel = [abs(left[i + c] - right[i + c]) for c in range(3)]
        deltas.append(max(per_channel))
        for channel in range(3):
            worst[channel] = max(worst[channel], per_channel[channel])
    beyond = [i for i, delta in enumerate(deltas) if delta > TOLERANCE]

    def on_edge(frame, pixel):
        x, y = pixel % FRAME, pixel // FRAME
        for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
            if 0 <= nx < FRAME and 0 <= ny < FRAME:
                other = (ny * FRAME + nx) * 4
                here = pixel * 4
                if any(abs(frame[other + c] - frame[here + c]) > 32
                       for c in range(3)):
                    return True
        return False

    interior = [p for p in beyond if not on_edge(left, p) and not on_edge(right, p)]
    print(f"GL renderer strings differ by host (Mesa vs ANGLE over Wine's "
          f"D3D11); bounds: per-channel tolerance {TOLERANCE}, edge slack "
          f"at most {EDGE_BOUND} of {FRAME * FRAME} pixels")
    if interior:
        pixel = interior[0]
        x, y = pixel % FRAME, pixel // FRAME
        raise SystemExit(
            f"frame mismatch in flat interior at {x},{y} "
            f"(linux {tuple(left[pixel * 4:pixel * 4 + 3])} vs wine "
            f"{tuple(right[pixel * 4:pixel * 4 + 3])})")
    if len(beyond) > EDGE_BOUND:
        raise SystemExit(
            f"{len(beyond)} pixels beyond tolerance exceed the "
            f"{EDGE_BOUND}-pixel edge bound (worst per-channel deltas "
            f"r{worst[0]} g{worst[1]} b{worst[2]})")
    print(f"fixture frames match within bounds: {len(beyond)} edge pixels "
          f"beyond tolerance, none in flat interior (worst per-channel "
          f"deltas r{worst[0]} g{worst[1]} b{worst[2]})")


def run_windows(toolchain, work, native, compare_against):
    """Build the fixture with the Windows GCC and run it on ANGLE."""
    compiler = toolchain / "w64devkit" / "bin" / "gcc.exe"
    build = ROOT / "build"
    executable = work / "scene-pixels.exe"
    wine = not native
    prefix = ["wine"] if wine else []

    def winpath(value):
        value = Path(value).resolve()
        return "Z:" + value.as_posix() if wine else str(value)

    subprocess.run(
        [*prefix, str(winpath(compiler) if wine else compiler),
         "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Isrc",
         "-I" + winpath(build / "windows/include"), "-DWIN32_LEAN_AND_MEAN", *SOURCES,
         "-L" + winpath(build / "windows/lib"), "-o", winpath(executable),
         "-langle"],
        cwd=ROOT, check=True)
    shutil.copyfile(build / "av_libglesv2.dll", work / "av_libglesv2.dll")
    environment = os.environ.copy()
    environment["HARMONY_DESKTOP_RECOVERY"] = "0"
    if native:
        subprocess.run([str(executable), str(work / "windows.raw")],
                       cwd=work, env=environment, check=True, timeout=120)
        print("Windows-native renderer fixture passed")
        compare(compare_against, work / "windows.raw")
        return
    if not shutil.which("wine"):
        raise SystemExit("wine is required on non-Windows hosts")
    environment.update(WINEPREFIX=str(work / "wine"), WINEARCH="win64",
                       WINEDEBUG="-all")
    display, server = private_display(work)
    try:
        environment["DISPLAY"] = display
        subprocess.run(["wineboot", "-i"], cwd=work, env=environment,
                       check=True, timeout=240)
        subprocess.run(["wine", winpath(executable),
                        winpath(work / "windows.raw")],
                       cwd=work, env=environment, check=True, timeout=240)
        print("Wine-observed ANGLE renderer fixture passed")
        compare(compare_against, work / "windows.raw")
    finally:
        # wineserver keeps writing into the prefix after wine exits;
        # ask it to shut down so scratch cleanup does not race it.
        subprocess.run(["wineserver", "-k"], cwd=work, env=environment,
                       check=False, timeout=30)
        server.terminate()
        server.wait(timeout=10)


def main():
    default = Path.home() / ".cache" / "ziran" / "windows-toolchain"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", type=Path, default=default,
                        help="directory tests/windows/toolchain.py fills")
    parser.add_argument("--skip-linux", action="store_true",
                        help="skip the Mesa baseline (for native Windows)")
    arguments = parser.parse_args()
    native = os.name == "nt"
    with tempfile.TemporaryDirectory(prefix="ziran-pixels-",
                                     ignore_cleanup_errors=True) as scratch:
        work = Path(scratch)
        baseline = work / "linux.raw"
        if not arguments.skip_linux:
            run_linux(work)
        run_windows(arguments.toolchain, work, native,
                    None if arguments.skip_linux else baseline)


if __name__ == "__main__":
    main()
