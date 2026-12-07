#!/usr/bin/env python3
"""Opt-in native input-to-observed-divider benchmark on physical Alpha."""
import argparse
import ctypes as C
import ctypes.util
import hashlib
import json
import math
import os
from pathlib import Path
import select
import signal
import socket
import statistics
import subprocess
import tempfile
import time
from PIL import ImageGrab


def stop(process):
    if process.poll() is None:
        os.killpg(process.pid, signal.SIGTERM)
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            os.killpg(process.pid, signal.SIGKILL)
            process.wait()


def summary(values):
    q1, _, q3 = statistics.quantiles(values, n=4, method="inclusive")
    low, high = q1 - 1.5 * (q3-q1), q3 + 1.5 * (q3-q1)
    kept = [value for value in values if low <= value <= high]
    return dict(median_ms=statistics.median(kept),
                p95_ms=sorted(kept)[math.ceil(len(kept)*.95)-1],
                excluded_indices=[i for i, value in enumerate(values) if not low <= value <= high])


def divider(image):
    color = (184, 200, 188)
    for x in range(150, 190):
        for y in range(90, 170):
            if all(image.getpixel((x, y+k))[:3] == color for k in range(24)):
                return x, y+12
    return None


def measure(executable, display, environment, scratch, count):
    xlib = C.CDLL(ctypes.util.find_library("X11"))
    xtest = C.CDLL(ctypes.util.find_library("Xtst"))
    xlib.XOpenDisplay.argtypes = [C.c_char_p]
    xlib.XOpenDisplay.restype = C.c_void_p
    for name in ("XFlush", "XCloseDisplay"):
        getattr(xlib, name).argtypes = [C.c_void_p]
    xtest.XTestFakeMotionEvent.argtypes = [C.c_void_p, C.c_int, C.c_int, C.c_int, C.c_ulong]
    xtest.XTestFakeButtonEvent.argtypes = [C.c_void_p, C.c_uint, C.c_int, C.c_ulong]
    connection = xlib.XOpenDisplay(display.encode())
    assert connection, "private input connection failed"
    env = dict(environment, DISPLAY=display, XDG_DATA_HOME=str(scratch/"data"),
               XDG_CONFIG_HOME=str(scratch/"config"), XDG_CACHE_HOME=str(scratch/"cache"))
    with tempfile.TemporaryFile() as diagnostics:
        process = subprocess.Popen([str(executable)], env=env, stdout=diagnostics,
                                   stderr=diagnostics, start_new_session=True)
        try:
            for _ in range(100):
                if process.poll() is not None:
                    diagnostics.seek(0)
                    raise RuntimeError(diagnostics.read(4096).decode(errors="replace"))
                image = ImageGrab.grab(xdisplay=display)
                position = divider(image)
                if position:
                    break
                time.sleep(.1)
            else:
                raise RuntimeError("fresh five-habit overview did not render its divider")
            x, y = position
            xtest.XTestFakeMotionEvent(connection, -1, x, y, 0)
            xtest.XTestFakeButtonEvent(connection, 1, 1, 0)
            xlib.XFlush(connection)
            time.sleep(.25)
            icon_reference = ImageGrab.grab(xdisplay=display).crop((24, 166, 60, 440)).tobytes()
            samples, changed_icon_polls = [], 0
            for index in range(count+5):
                target = x+1+(index*37)%150
                started = time.perf_counter_ns()
                xtest.XTestFakeMotionEvent(connection, -1, target, y, 0)
                xlib.XFlush(connection)
                while True:
                    image = ImageGrab.grab(xdisplay=display)
                    if image.crop((24, 166, 60, 440)).tobytes() != icon_reference:
                        changed_icon_polls += 1
                    if all(image.getpixel((target, y+k))[:3] == (184, 200, 188) for k in (-8, 0, 8)):
                        break
                    if time.perf_counter_ns()-started > 3_000_000_000:
                        raise RuntimeError("divider did not reach the requested position")
                    time.sleep(.001)
                elapsed = (time.perf_counter_ns()-started)/1e6
                if index >= 5:
                    samples.append(elapsed)
            xtest.XTestFakeButtonEvent(connection, 1, 0, 0)
            xlib.XFlush(connection)
            return dict(samples_ms=samples, summary=summary(samples),
                        changed_stationary_icon_polls=changed_icon_polls)
        finally:
            stop(process)
            xlib.XCloseDisplay(connection)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--program", nargs=2, action="append", required=True)
    parser.add_argument("--samples", type=int, default=60)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if socket.gethostname().split(".")[0] != "alpha" or subprocess.run(
            ["systemd-detect-virt"], capture_output=True, text=True).stdout.strip() != "none":
        parser.error("run on Alpha's physical host")
    if args.samples < 8:
        parser.error("at least eight samples required")
    output = args.output.expanduser().absolute()
    if any((parent/".git").exists() for parent in output.parents):
        parser.error("raw reports belong outside source checkouts")
    programs = {label: Path(path).resolve(strict=True) for label, path in args.program}
    if len(programs) != len(args.program):
        parser.error("program labels must be distinct")
    env = dict(os.environ, HARMONY_DESKTOP_RECOVERY="0", LC_ALL="C.UTF-8", XMODIFIERS="@im=none")
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
        env.pop(name, None)
    result = dict(host=socket.gethostname(), endpoint="private XTest input to observed divider pixels; includes capture overhead",
                  dataset="fresh five-starter guest overview; name widths 151–300px", programs={}, load_before=os.getloadavg())
    with tempfile.TemporaryDirectory(prefix="ziran-resize-") as temporary:
        scratch = Path(temporary)
        r, w = os.pipe()
        with tempfile.TemporaryFile() as diagnostics:
            display_host = subprocess.Popen(["Xvfb", "-displayfd", str(w), "-screen", "0", "1100x900x24", "-nolisten", "tcp"],
                                            env=env, pass_fds=(w,), stdout=diagnostics, stderr=diagnostics, start_new_session=True)
            os.close(w)
            try:
                assert select.select([r], [], [], 5)[0], "private display failed"
                display = ":"+os.read(r, 32).decode().strip()
                for label, executable in programs.items():
                    measurement = measure(executable, display, env, scratch/label, args.samples)
                    result["programs"][label] = dict(path=str(executable), sha256=hashlib.sha256(executable.read_bytes()).hexdigest(), **measurement)
                    print(label, json.dumps(measurement["summary"]), "changed icon polls:", measurement["changed_stationary_icon_polls"], flush=True)
            finally:
                os.close(r)
                stop(display_host)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(result, indent=2)+"\n")


if __name__ == "__main__":
    main()
