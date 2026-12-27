#!/usr/bin/env python3
"""Check text and display scaling of Windows programs.

text_pixels.c draws lines of text through the Windows host and the shared
renderer, checks the pixels and compares a line with what DirectWrite lays out
and draws by itself. text_scale.c opens windows at a display scale of 100, 125,
150 and 200 % and checks their size, pointer positions and the move to a display
with another scale. Input is sent as window messages only.
text_retire.c changes one label on every capture and checks that the old masks
are retired while memory stays flat.

On Windows both use the person's own settings and scale; --every-setting, for test
machines, also switches ClearType and smoothing off for a moment. Elsewhere they run under
Wine on a private X server with a new prefix, and the results are Wine-observed:
a stand-in (text_stripes.c) supplies the ClearType coverage Wine's DirectWrite
lacks. `make compiler-windows` provides ANGLE before this runs.
"""
import argparse
import contextlib
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import struct
import sys
import tempfile
import zlib

ROOT = Path(__file__).resolve().parents[2]
NATIVE = os.name == "nt"
SCALES = (96, 120, 144, 192)

HOST = [
    "tests/windows/text_host.c",
    "tests/windows/gpu_scene_host.c",
    "src/platform/windows/fonts.c",
    "src/platform/windows/gpu_text.c",
    "src/platform/windows/gpu_capture.c",
    "src/platform/windows/images.c",
    "src/platform/gpu/scene.c", "src/ui/glide.c",
    "src/platform/gpu/renderer.c",
    "src/platform/gpu/three_snapshot.c",
    "src/ui/masks.c",
    "src/ui/text_input.c",
    "src/ui/text_layout.c",
    "src/ui/text_field.c",
    "src/ui/bidi.c",
    "src/ui/svg.c",
    "src/ui/svg_path.c",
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
]
PROGRAMS = {
    "text-pixels": ["tests/windows/text_pixels.c", "tests/windows/text_stripes.c"],
    "text-scale": ["tests/windows/text_scale.c", "src/platform/windows/window.c",
                   "src/platform/windows/clipboard.c", "src/platform/windows/host.c"],
    # It includes gpu_text.c itself, to count the cached masks.
    "text-retire": ["tests/windows/text_retire.c"],
}
# The pixel test draws its reference line itself.
OWN_LIBRARIES = {"text-pixels": ["-lgdi32"], "text-scale": [], "text-retire": ["-lpsapi"]}


def program_libraries():
    """What ziran-run.exe links, so a library missing there is missing here too."""
    rule = re.search(r"^\$\(BUILD_DIR\)/ziran-run\.exe:.*\n(?:\t.*\n)+",
                     (ROOT / "Makefile").read_text(), re.MULTILINE).group()
    return re.findall(r"(?<=\s)-l\w+", rule)


def build(compiler, libraries, work):
    """Compile both programs at once."""
    running = []
    for name, sources in PROGRAMS.items():
        host = [path for path in HOST
                if name != "text-retire" or not path.endswith("gpu_text.c")]
        command = [compiler, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Isrc",
                   f"-I{libraries / 'windows/include'}", "-static",
                   "-DWIN32_LEAN_AND_MEAN", "-DZIRAN_UI", *sources, *host,
                   f"-L{libraries / 'windows/lib'}", "-o", str(work / f"{name}.exe"),
                   *OWN_LIBRARIES[name], *program_libraries()]
        running.append((name, subprocess.Popen(command, cwd=ROOT)))
    failed = [name for name, process in running if process.wait()]
    if failed:
        raise SystemExit(f"cannot build {', '.join(failed)}")
    shutil.copyfile(libraries / "av_libglesv2.dll", work / "av_libglesv2.dll")
    for font in ("regular.ttf", "regular.woff", "regular.woff2", "heavy.ttf"):
        shutil.copyfile(ROOT / "tests/windows/fonts" / font, work / font)


@contextlib.contextmanager
def private_wine(prefix):
    """Wine with this prefix on its own X server; yields the environment."""
    for tool in ("wine", "wineserver", "Xvfb"):
        if not shutil.which(tool):
            raise SystemExit(f"{tool} is required on non-Windows hosts")
    environment = os.environ.copy()
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY",
                 "DBUS_SESSION_BUS_ADDRESS"):
        environment.pop(name, None)
    environment.update(HARMONY_DESKTOP_RECOVERY="0", WINEPREFIX=str(prefix),
                       WINEARCH="win64", WINEDEBUG="-all",
                       # No offers to install Mono and Gecko, no debugger.
                       WINEDLLOVERRIDES="mscoree,mshtml,winedbg.exe=")
    ready, report = os.pipe()
    # Larger than any window here: Wine keeps framed windows inside the screen.
    server = subprocess.Popen(
        ["Xvfb", "-displayfd", str(report), "-screen", "0", "1280x1024x24",
         "-nolisten", "tcp"], pass_fds=[report], env=environment,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    os.close(report)
    try:
        with os.fdopen(ready) as stream:
            number = stream.readline().strip()
        if not number:
            raise SystemExit("the private X server did not start")
        environment["DISPLAY"] = f":{number}"
        if not (prefix / "system.reg").exists():
            subprocess.run(["wineboot", "-i"], env=environment, check=True, timeout=300,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        yield environment
    finally:
        # Wait as well: its programs still write to the prefix, which is removed next.
        for option in ("-k", "-w"):
            subprocess.run(["wineserver", option], env=environment, check=False,
                           timeout=30)
        server.terminate()
        server.wait(timeout=10)


def run_wine(work, prefix, pictures):
    with private_wine(prefix) as environment:
        def wine(*command, quiet=False):
            return subprocess.run(["wine", *command], cwd=work, env=environment,
                                  timeout=60, stderr=subprocess.DEVNULL,
                                  stdout=subprocess.DEVNULL if quiet else None
                                  ).returncode

        failed = wine("text-pixels.exe", "Z:" + pictures.as_posix())
        for dpi in SCALES:
            wine("reg", "add", r"HKCU\Control Panel\Desktop", "/v", "LogPixels", "/t",
                 "REG_DWORD", "/d", str(dpi), "/f", quiet=True)
            # Wine reads the scale when its server starts.
            subprocess.run(["wineserver", "-w"], env=environment, check=False,
                           timeout=30)
            failed |= wine("text-scale.exe", str(dpi))
        failed |= wine("text-retire.exe")
    return failed


def run_native(work, pictures, every_setting):
    def run(program, *arguments):
        code = subprocess.run([str(work / program), *arguments], cwd=work,
                              timeout=120).returncode
        # A crash prints nothing by itself.
        if code not in (0, 1):
            print(f"{program} ended with code 0x{code & 0xffffffff:08x}", flush=True)
        return code

    failed = run("text-pixels.exe", str(pictures),
                 *(["every-setting"] if every_setting else []))
    return failed | run("text-scale.exe") | run("text-retire.exe")


def enlarge(source, target, zoom=4):
    """Write a PPM as a PNG with every pixel ZOOM times as large, unfiltered."""
    _, size, _, pixels = source.read_bytes().split(b"\n", 3)
    width, height = map(int, size.split())
    rows = bytearray()
    for y in range(height):
        row = pixels[y * width * 3:(y + 1) * width * 3]
        wide = b"".join(row[x:x + 3] * zoom for x in range(0, len(row), 3))
        rows += (b"\0" + wide) * zoom

    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data
                + struct.pack(">I", zlib.crc32(kind + data)))

    target.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width * zoom, height * zoom, 8, 2,
                                     0, 0, 0))
        + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", help="the Windows GCC",
                        default="gcc" if NATIVE else os.environ.get(
                            "ZIRAN_WINDOWS_CC", "x86_64-w64-mingw32-gcc"))
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build")
    parser.add_argument("--prefix", type=Path,
                        help="a test's Wine prefix to use again; default: a new one")
    parser.add_argument("--pictures", type=Path,
                        help="write the frames here, enlarged four times")
    parser.add_argument("--every-setting", action="store_true",
                        help="on Windows, try ClearType, gray and hard edges in turn")
    arguments = parser.parse_args()
    # A stopped test removes its folder too; a Wine prefix takes more than a gigabyte.
    signal.signal(signal.SIGTERM, lambda *_: sys.exit("stopped"))
    with tempfile.TemporaryDirectory(prefix="ziran-text-",
                                     ignore_cleanup_errors=NATIVE) as scratch:
        work = Path(scratch)
        frames = work / "frames"
        frames.mkdir()
        build(arguments.cc, arguments.build_dir.resolve(), work)
        if NATIVE:
            failed = run_native(work, frames, arguments.every_setting)
        else:
            prefix = (arguments.prefix or work / "wine").resolve()
            failed = run_wine(work, prefix, frames)
        if arguments.pictures:
            arguments.pictures.mkdir(parents=True, exist_ok=True)
            for frame in sorted(frames.glob("*.ppm")):
                enlarge(frame, arguments.pictures / f"{frame.stem}-x4.png")
    if failed:
        raise SystemExit("Windows text checks failed")
    print("Windows text checks passed" + ("" if NATIVE else " (Wine-observed)"))


if __name__ == "__main__":
    main()
