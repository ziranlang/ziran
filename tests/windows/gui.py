#!/usr/bin/env python3
"""Headless GUI checks for the Windows counter fixture (Wine-observed).

Builds the fixture once as a ZX image plus a native exe, then drives each
flavor through tests/windows/gui.c under Wine on a private display: the
window appears with the reactive title, clicks advance the counter, a
click outside the button is ignored, the frame survives a resize and a
cover/uncover round trip, and closing exits cleanly. All input arrives as
window messages and every pixel is read from the private X server, so the
real desktop is never touched. Results are Wine-observed (ANGLE over
Wine's D3D11 and CPU rendering through GDI).
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import threading
import zlib

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = ROOT / "tests" / "windows" / "counter" / "main.tsx"
EXAMPLE = ROOT / "examples" / "windows-app" / "main.tsx"

DRIVER = "tests/windows/gui.c"
INIT_W, INIT_H = 220, 140
RESIZE_W, RESIZE_H = 340, 240
CLICK = (110, 78)  # the button spans client (50,60)-(170,96)
OUTSIDE = (110, 30)  # inside the client, off the button
SCREEN_W, SCREEN_H = 640, 480

BG = (0x10, 0x10, 0x10)
BUTTON = (0x2d, 0x6c, 0xdf)
TOLERANCE = 4


def clean_environment():
    environment = os.environ.copy()
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY",
                 "DBUS_SESSION_BUS_ADDRESS", "BUILD_DIR",
                 "ZIRAN_RUN_CONFIG", "ZIRAN_RUN_CONFIG_FD", "ZIRAN_RENDERER"):
        environment.pop(name, None)
    environment["HARMONY_DESKTOP_RECOVERY"] = "0"
    return environment


def private_display(work):
    """Start a private Xvfb; return its DISPLAY name."""
    if not shutil.which("Xvfb"):
        raise SystemExit("Xvfb is required for the Wine GUI checks")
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
         f"{SCREEN_W}x{SCREEN_H}x24", "-nolisten", "tcp",
         # Without this the server restarts whenever its last client leaves,
         # and a program that connects meanwhile finds no display.
         "-noreset"],
        stdout=log, stderr=log)
    log.close()
    socket = Path(f"/tmp/.X11-unix/X{display}")
    import time
    for _ in range(100):
        # The socket file appearing does not mean the server accepts
        # connections yet; a wine launch that races it fails platform_open
        # or hangs inside EGL, so wait for a real server reply.
        probe = subprocess.run(["xdpyinfo", "-display", f":{display}"],
                               stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL, timeout=10)
        if probe.returncode == 0:
            return f":{display}", server
        if server.poll() is not None:
            raise SystemExit("the private Xvfb exited immediately")
        time.sleep(0.1)
    server.terminate()
    raise SystemExit("the private Xvfb never opened its socket")


class Frame:
    """One root-window capture: an xwd dump with lazy pixel access."""

    def __init__(self, raw, meta, origin_x, origin_y):
        self.raw = raw
        self.meta = meta
        self.origin_x = origin_x
        self.origin_y = origin_y

    def pixel(self, x, y):
        (width, height, byte_order, bits_per_pixel, bytes_per_line,
         red_mask, green_mask, blue_mask, data) = self.meta
        sx = x - self.origin_x
        sy = y - self.origin_y
        if not (0 <= sx < width and 0 <= sy < height):
            raise SystemExit(f"sample {x},{y} falls outside the capture")
        # ZPixmap stores each pixel in ceil(bits_per_pixel / 8) bytes;
        # bytes_per_line only pads the row (a 640-wide 24-bit line is 1920
        # pixels plus padding to 2560 on Xvfb).
        unit_bytes = max(1, (bits_per_pixel + 7) // 8)
        start = sy * bytes_per_line + sx * unit_bytes
        unit = int.from_bytes(data[start:start + unit_bytes],
                              "little" if byte_order == 0 else "big")

        def channel(mask):
            if not mask:
                return 0
            shifted = mask
            shift = 0
            while not shifted & 1:
                shifted >>= 1
                shift += 1
            bits = shifted.bit_length()
            value = (unit & mask) >> shift
            return value if bits == 8 else (value * 255) // ((1 << bits) - 1)

        return (channel(red_mask), channel(green_mask), channel(blue_mask))


def capture(display):
    # xwd visits every window and fails when one closes meanwhile.
    for _ in range(5):
        result = subprocess.run(["xwd", "-root", "-silent", "-display", display],
                                stdout=subprocess.PIPE, timeout=30)
        if result.returncode == 0:
            break
    result.check_returncode()
    dump = result.stdout
    header = struct.unpack(">25I", dump[:100])
    header_size, _, _, _, width, height = header[:6]
    byte_order, _, _, _, bits_per_pixel, bytes_per_line = header[7:13]
    red_mask, green_mask, blue_mask = header[14:17]
    ncolors = header[19]
    meta = (width, height, byte_order, bits_per_pixel, bytes_per_line,
            red_mask, green_mask, blue_mask, dump[header_size + ncolors * 12:])
    return Frame(dump, meta, 0, 0)


def near(actual, wanted, tolerance=TOLERANCE, what=""):
    if max(abs(a - b) for a, b in zip(actual, wanted)) > tolerance:
        raise SystemExit(f"{what}: pixel {actual} is not within {tolerance} "
                         f"of {wanted}")


def save_png(frame, path):
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    rows = b"".join(b"\0" + bytes(value for x in range(SCREEN_W)
                                  for value in frame.pixel(x, y))
                    for y in range(SCREEN_H))
    path.write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", SCREEN_W, SCREEN_H, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def shows_button(frame):
    return any(frame.pixel(x, y) == BUTTON
               for y in range(0, SCREEN_H, 4) for x in range(0, SCREEN_W, 4))


def shows_text(frame):
    """Dark letters on a white page: a thin stroke with white on both sides."""
    for y in range(SCREEN_H):
        row = "".join("W" if min(pixel) > 250 else "D" if max(pixel) < 96 else "-"
                      for pixel in (frame.pixel(x, y) for x in range(SCREEN_W)))
        if re.search("W{12}-{0,3}D{1,8}-{0,3}W{8}", row):
            return True
    return False


def static_frame(display, client, what, attempts=40):
    """The fixture scene is static at every marker, but a cold prefix's
    first ANGLE draws present progressively over several seconds; capture
    until the known background and button pixels hold."""
    import time
    x, y, w, h = client
    for attempt in range(attempts):
        frame = capture(display)
        try:
            near(frame.pixel(x + w - 8, y + h - 8), BG,
                 what=f"{what} background")
            near(frame.pixel(x + CLICK[0], y + CLICK[1]), BUTTON,
                 what=f"{what} button")
            return frame
        except SystemExit:
            if attempt + 1 == attempts:
                raise
            time.sleep(0.5)


def check_small_state(frame, client, what):
    """The 220x140 state: dark bg, the blue button, white label glyphs."""
    x, y, w, h = client
    near(frame.pixel(x + w - 8, y + h - 8), BG, what=f"{what} background")
    near(frame.pixel(x + CLICK[0], y + CLICK[1]), BUTTON,
         what=f"{what} button")
    bright = any(max(frame.pixel(x + 16 + dx, y + 14 + dy)) > 200
                 for dx in range(56) for dy in range(20))
    if not bright:
        raise SystemExit(f"{what}: no white label glyphs around 16,14")


def compare(reference, other, what):
    """Same-stack frames: tolerance in flat interiors, 1% AA-edge slack."""
    (width, height, _, _, bytes_per_line, _, _, _, left) = reference.meta
    right = other.meta[8]
    if len(left) != len(right):
        raise SystemExit(f"{what}: frame sizes differ")
    unit_bytes = max(1, (reference.meta[3] + 7) // 8)
    beyond = 0
    worst = 0
    for y in range(height):
        row = y * bytes_per_line
        for x in range(width):
            start = row + x * unit_bytes
            delta = max(abs(left[start + c] - right[start + c])
                        for c in range(3))
            if delta > TOLERANCE:
                beyond += 1
                if delta > worst:
                    worst = delta
    bound = width * height // 100
    if beyond > bound:
        raise SystemExit(f"{what}: {beyond} pixels beyond tolerance exceed "
                         f"the {bound}-pixel edge bound (worst delta {worst})")
    print(f"{what}: frames match within bounds ({beyond} edge pixels beyond "
          f"tolerance, worst delta {worst})")


def drive_flavor(prefix, command, work, display, environment, checks):
    """Run gui.exe for one app flavor, capturing pixels at each marker. A
    fresh Wine prefix can lose its first window open (platform_open races
    the prefix's GPU warm-up), so a launch that never showed a window
    restarts once; failures after the window shows are real."""
    if _drive_flavor(prefix, command, work, display, environment, checks):
        return
    print(f"[{prefix}] the first launch lost the window open; retrying")
    if not _drive_flavor(prefix, command, work, display, environment, checks):
        raise SystemExit(f"{prefix}: the app never opened a window")


def _drive_flavor(prefix, command, work, display, environment, checks):
    """One launch; returns False only when the app never opened a window
    (the retryable fresh-prefix race); later failures raise. The driver's
    streams go through files, not pipes: Wine's daemonized processes
    inherit pipe write ends, which would hold EOF open forever after the
    driver exits."""
    client = None
    reference = None
    resized = None
    print(f"[{prefix}] launching {' '.join(map(str, command))}")
    out = (work / f"{prefix}-out.log").open("wb")
    err = (work / f"{prefix}-err.log").open("wb")
    process = subprocess.Popen(["wine", *[str(part) for part in command]],
                               cwd=work, env=environment, stdout=out,
                               stderr=err)
    import threading
    import time
    watchdog = threading.Timer(150, process.kill)
    watchdog.start()

    def handle(text):
        nonlocal client, reference, resized
        marker, _, detail = text.partition(" ")
        print(f"[{prefix}] {text}")
        if marker == "client":
            where, _, size = detail.partition(" ")
            left, top = (int(v) for v in where.split(","))
            width, height = (int(v) for v in size.split("x"))
            client = (left, top, width, height)
        elif marker == "outside":
            frame = static_frame(display, client, f"{prefix} initial")
            check_small_state(frame, client, f"{prefix} initial")
        elif marker == "resized":
            resized = static_frame(display, client, f"{prefix} resized")
            check_small_state(resized, client, f"{prefix} resized")
        elif marker == "exposed":
            for attempt in range(4):
                try:
                    compare(resized, capture(display), f"{prefix} expose")
                    break
                except SystemExit:
                    if attempt == 3:
                        raise
                    print(f"[{prefix}] expose frame unsettled; recapturing")
                    import time
                    time.sleep(0.3)
        elif marker == "exit":
            code = int(detail)
            if code != 0:
                raise SystemExit(f"{prefix}: app exited {code}, wanted 0")

    reader = (work / f"{prefix}-out.log").open("rb")
    try:
        seen = 0
        buffer = b""
        while True:
            reader.seek(seen)
            chunk = reader.read()
            seen += len(chunk)
            buffer += chunk
            *lines, buffer = buffer.split(b"\n")
            for raw in lines:
                handle(raw.decode("utf-8", "replace").strip())
            if process.poll() is not None:
                if buffer.strip():
                    handle(buffer.decode("utf-8", "replace").strip())
                break
            time.sleep(0.05)
        reader.close()
        process.wait(timeout=30)
    finally:
        watchdog.cancel()
        if process.poll() is None:
            process.kill()
        reader.close()
        err.close()
        out.close()
        stderr = (work / f"{prefix}-err.log").read_text(
            encoding="utf-8", errors="replace")
    if process.returncode != 0:
        if client is None:
            # The app never showed a window — the retryable fresh-prefix
            # warm-up race; the driver's stderr names the losing stage.
            print(f"[{prefix}] window never opened (driver exit "
                  f"{process.returncode}): {stderr.strip() or 'no stderr'}")
            return False
        raise SystemExit(f"{prefix}: driver exit {process.returncode}\n{stderr}")
    checks.append(prefix)
    return True


def main():
    default = Path.home() / ".cache" / "ziran" / "windows-toolchain"
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", type=Path, default=default,
                        help="directory tests/windows/toolchain.py fills")
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build",
                        help="directory holding ziran-compile.exe and ziran-run.exe")
    parser.add_argument("--picture", type=Path,
                        help="PNG file for the screen of a page that didn't show")
    arguments = parser.parse_args()
    for name in ("ziran-compile.exe", "ziran-run.exe", "ziran-runw.exe"):
        if not (arguments.build_dir / name).is_file():
            parser.error(f"Build {name} with make windows first")
    compiler = arguments.toolchain / "w64devkit" / "bin" / "gcc.exe"
    if not compiler.exists():
        parser.error(f"missing {compiler}; run tests/windows/toolchain.py first")
    if not shutil.which("wine"):
        raise SystemExit("wine is required on non-Windows hosts")
    version = subprocess.run(["wine", "--version"], capture_output=True, text=True,
                             check=True).stdout.strip()
    if int(re.match(r"wine-(\d+)", version).group(1)) < 10:
        raise SystemExit(f"{version} draws empty windows: its shader compiler ignores "
                         "where ANGLE places a value. Use Wine 10 or later.")

    with tempfile.TemporaryDirectory(prefix="ziran-gui-",
                                     ignore_cleanup_errors=True) as scratch:
        work = Path(scratch)
        environment = clean_environment()
        environment.update(WINEPREFIX=str(work / "wine"), WINEARCH="win64",
                           WINEDEBUG="-all")

        def winpath(value):
            value = Path(value).resolve()
            return "Z:" + value.as_posix()

        # Initialize the Wine prefix first: every later wine call (the
        # driver compile, the fixture builds) reuses it instead of racing
        # an implicit bootstrap against the first window open.
        subprocess.run(["wineboot", "-i"], cwd=work, env=environment,
                       check=True, timeout=240)
        subprocess.run(["wine", str(winpath(compiler)), "-std=gnu11", "-O2",
                        "-Wall", "-Wextra", "-municode",
                        "-o", winpath(work / "gui.exe"),
                        winpath(ROOT / DRIVER), "-lgdi32"],
                       cwd=work, env=environment, check=True, timeout=240)

        compiler_exe = arguments.build_dir / "ziran-compile.exe"
        runner_exe = arguments.build_dir / "ziran-run.exe"
        environment["CC"] = winpath(compiler)
        environment["ZIRAN_CLANG"] = winpath(arguments.toolchain / "llvm" / "bin" / "clang.exe")
        environment["ZIRAN_ROOT"] = winpath(ROOT)
        environment["XDG_CACHE_HOME"] = winpath(work / "cache")
        (work / "cache").mkdir()
        for key in ("LOCALAPPDATA", "APPDATA"):
            directory = work / key.lower()
            directory.mkdir()
            environment[key] = winpath(directory)

        image = work / "counter.zx"
        # The fixture image builds once; both flavors consume this build.
        subprocess.run(["wine", str(winpath(compiler_exe)), "build",
                        winpath(FIXTURE), "-o", winpath(image)],
                       cwd=work, env=environment, check=True, timeout=240)
        if not image.is_file():
            raise SystemExit("the fixture image did not build")
        native = work / "counter.exe"
        subprocess.run(["wine", str(winpath(compiler_exe)), "build",
                        winpath(FIXTURE), "--target", "native",
                        "-o", winpath(native)],
                       cwd=work, env=environment, check=True, timeout=600)
        if not native.is_file():
            raise SystemExit("the fixture native exe did not build")

        display, server = private_display(work)
        checks = []
        try:
            environment["DISPLAY"] = display
            # The steps above ran without a display. Their desktop process has
            # no screen, and a window that joins it fails with error 1400.
            subprocess.run(["wineserver", "-k"], cwd=work, env=environment,
                           check=False, timeout=30)
            environment["WINEDEBUG"] = "fixme-all,err+all"
            from errorbox import run_error_box_tests
            run_error_box_tests(arguments.build_dir, work, winpath(compiler), winpath,
                                environment, True)
            run_environment = dict(environment)
            for name in ("CC", "ZIRAN_CLANG", "ZIRAN_ROOT"):
                run_environment.pop(name, None)
            # Both programs load their DLLs from their own folder, so neither
            # gets a toolchain on its search path.
            # The driver binary leads every command and takes the scripted
            # geometry, then the app: it spawns the app itself and prints
            # the markers gui.py captures pixels between.
            def drive_command(app, *extra):
                return [winpath(work / "gui.exe"),
                        str(INIT_W), str(INIT_H), str(RESIZE_W), str(RESIZE_H),
                        str(CLICK[0]), str(CLICK[1]), str(OUTSIDE[0]),
                        str(OUTSIDE[1]), winpath(app),
                        *(winpath(part) for part in extra)]

            # The first ANGLE draw on a fresh prefix compiles its shader
            # cache and presents progressively; run each flavor once and
            # wait for the button to appear anywhere on the root, so the
            # marker captures see settled frames quickly.
            def warm_up(name, command, program=None, ready=shows_button):
                """Launch the app bare (no driver), wait until its page shows,
                then kill it by image name."""
                print(f"[{name}] warming the shader cache", flush=True)
                warm_err = (work / f"{name}-warm.err").open("wb")
                warm = subprocess.Popen(["wine", *[str(part) for part in
                                                   command]],
                                        cwd=work, env=run_environment,
                                        stdout=warm_err, stderr=warm_err)
                import time
                began = time.time()
                settled = False
                while time.time() - began < 90:
                    frame = capture(display)
                    if ready(frame):
                        settled = True
                        break
                    if warm.poll() is not None:
                        break
                    time.sleep(0.5)
                image = program or command[0].rsplit("/", 1)[-1]
                subprocess.run(["wine", "taskkill", "/F", "/IM", image],
                               cwd=work, env=run_environment, check=False,
                               timeout=60)
                warm.wait(timeout=30)
                warm_err.close()
                if not settled:
                    if arguments.picture:
                        save_png(frame, arguments.picture)
                    raise SystemExit(
                        f"{name}: the warm-up launch never rendered the "
                        f"fixture (exit {warm.returncode}): "
                        f"{(work / f'{name}-warm.err').read_text(encoding='utf-8', errors='replace').strip() or 'no stderr'}")
                subprocess.run(["wineserver", "-k"], cwd=work,
                               env=environment, check=False, timeout=30)

            warm_up("native", [winpath(native)])
            drive_flavor("native", drive_command(native), work, display,
                         run_environment, checks)
            warm_up("runner", [winpath(runner_exe), winpath(image)])
            drive_flavor("runner", drive_command(runner_exe, image), work,
                         display, run_environment, checks)
            # Drive the same portable image through the CPU compositor. In particular,
            # cover/uncover and resize must repaint the GDI surface correctly.
            drive_flavor("runner-cpu", drive_command(runner_exe, image), work,
                         display, run_environment | {"ZIRAN_RENDERER": "cpu"}, checks)
            # The compiler starts the runner itself for `ziran run`. The first
            # app of the guide gives its text no color and must still show it.
            run_environment = dict(environment)
            warm_up("ziran run", [winpath(compiler_exe), "run", winpath(EXAMPLE)],
                    runner_exe.name, shows_text)
            checks.append("ziran run")
        finally:
            # wineserver keeps writing into the prefix after wine exits;
            # ask it to shut down so scratch cleanup does not race it.
            subprocess.run(["wineserver", "-k"], cwd=work, env=environment,
                           check=False, timeout=30)
            server.terminate()
            server.wait(timeout=10)
    print(f"GUI checks passed (Wine-observed) for: {', '.join(checks)}")


if __name__ == "__main__":
    main()
