#!/usr/bin/env python3
"""Measure real desktop artifacts on Alpha, in a private display and data scope.

This is a startup/idle baseline, not a feature-parity or interaction benchmark.
Store raw samples outside a checkout. No existing process or data is touched.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import random
import select
import signal
import socket
import statistics
import subprocess
import tempfile
import time

from PIL import ImageGrab


def stop(child):
    if child.poll() is None:
        os.killpg(child.pid, signal.SIGTERM)
        try:
            child.wait(timeout=5)
        except subprocess.TimeoutExpired:
            os.killpg(child.pid, signal.SIGKILL)
            child.wait(timeout=5)


def memory(pid):
    values = {}
    for line in Path(f"/proc/{pid}/status").read_text().splitlines():
        if line.startswith(("VmRSS:", "VmHWM:")):
            name, amount, unit = line.split()
            assert unit == "kB"
            values[name[:-1]] = int(amount) * 1024
    return values


def sample(executable, display, directory, environment, settle, frame=None):
    environment = dict(environment)
    environment.update(DISPLAY=display, XDG_DATA_HOME=str(directory / "data"),
                       XDG_CONFIG_HOME=str(directory / "config"), XDG_CACHE_HOME=str(directory / "cache"),
                       ENTITY_DATA=str(directory / "entity"), KRYON_APP_DATA=str(directory / "habits"),
                       WAOZI_ACCOUNT_DATA=str(directory / "accounts"))
    with tempfile.TemporaryFile() as output:
        subprocess.run(["xsetroot", "-solid", "black"], env=environment, check=True)
        if len(ImageGrab.grab(xdisplay=display).getcolors(1100 * 900)) != 1:
            raise RuntimeError("private display contains pixels from a previous process")
        started = time.perf_counter_ns()
        child = subprocess.Popen([str(executable)], env=environment, stdout=output, stderr=output,
                                 start_new_session=True)
        try:
            for _ in range(1500):
                if child.poll() is not None:
                    output.seek(0)
                    raise RuntimeError(f"{executable.name} exited {child.returncode}: " + output.read(4096).decode(errors="replace"))
                image = ImageGrab.grab(xdisplay=display)
                # Uniform window backgrounds and the black root are not a frame.
                # The endpoint is observed pixels, not a mapped window or usability.
                colors = image.getcolors(image.width * image.height)
                if colors is None or len(colors) > 32:
                    first_frame = time.perf_counter_ns() - started
                    break
                time.sleep(0.005)
            else:
                raise RuntimeError(f"{executable.name}: no nonuniform frame within deadline")
            time.sleep(settle)
            if child.poll() is not None:
                raise RuntimeError(f"{executable.name} exited after its first frame")
            usage = memory(child.pid)
            first_frame_image = hashlib.sha256(image.tobytes()).hexdigest()
            if frame is not None:
                ImageGrab.grab(xdisplay=display).save(frame)
            return dict(first_nonuniform_frame_ns=first_frame, observed_frame_sha256=first_frame_image,
                        idle_rss_bytes=usage["VmRSS"], observed_peak_rss_bytes=usage["VmHWM"])
        finally:
            stop(child)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--program", action="append", nargs=2, metavar=("LABEL", "EXECUTABLE"), required=True)
    parser.add_argument("--samples", type=int, default=9)
    parser.add_argument("--settle", type=float, default=1.0)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if socket.gethostname().split(".")[0] != "alpha":
        parser.error("desktop timings must run on Alpha's physical host")
    virtual = subprocess.run(["systemd-detect-virt"], capture_output=True, text=True).stdout.strip()
    if virtual != "none":
        parser.error(f"physical host required, reported virtualization: {virtual}")
    if args.samples < 1 or not 0 <= args.settle <= 10:
        parser.error("samples must be positive; settle must be between 0 and 10 seconds")
    output = args.output.expanduser().absolute()
    checkout = next((parent for parent in Path(__file__).resolve().parents if (parent / ".git").exists()), None)
    if checkout is not None and output.is_relative_to(checkout):
        parser.error("raw results belong outside the checkout")
    programs = {label: Path(name).resolve(strict=True) for label, name in args.program}
    if len(programs) != len(args.program):
        parser.error("program labels must be distinct")
    environment = dict(os.environ)
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
        environment.pop(name, None)
    environment.update(HARMONY_DESKTOP_RECOVERY="0", LC_ALL="C.UTF-8", XMODIFIERS="@im=none",
                       SDL_VIDEODRIVER="x11", SDL_RENDER_DRIVER="opengl", LIBGL_ALWAYS_SOFTWARE="1")
    result = dict(host=socket.gethostname(), platform=platform.platform(), virtualization=virtual,
                  endpoint="first observed nonuniform frame; includes pixel sampling overhead",
                  dataset="fresh isolated guest data for every process", samples_per_program=args.samples,
                  settle_seconds=args.settle, feature_parity=False, warm_filesystem_cache=True,
                  load_before=os.getloadavg(), programs={}, order=[])
    output.parent.mkdir(parents=True, exist_ok=True)
    for label, executable in programs.items():
        result["programs"][label] = dict(path=str(executable), bytes=executable.stat().st_size,
            sha256=hashlib.sha256(executable.read_bytes()).hexdigest(), samples=[])
    with tempfile.TemporaryDirectory(prefix="ziran-habits-bench-") as scratch:
        directory = Path(scratch)
        read_fd, write_fd = os.pipe()
        with tempfile.TemporaryFile() as diagnostics:
            display_host = subprocess.Popen(["Xvfb", "-displayfd", str(write_fd), "-screen", "0", "1100x900x24", "-nolisten", "tcp"],
                env=environment, pass_fds=(write_fd,), stdout=diagnostics, stderr=diagnostics, start_new_session=True)
            os.close(write_fd)
            try:
                if not select.select([read_fd], [], [], 5)[0]:
                    raise RuntimeError("private display did not start")
                display = ":" + os.read(read_fd, 32).decode().strip()
                if not display[1:].isdigit():
                    raise RuntimeError("invalid private display number")
                labels = list(programs)
                for index, label in enumerate(labels):
                    warm_root = directory / f"warm-{index}"
                    warm_root.mkdir()
                    sample(programs[label], display, warm_root, environment, args.settle)
                for trial in range(args.samples):
                    random.Random(20261207 + trial).shuffle(labels)
                    for label in labels:
                        sample_root = directory / f"{trial}-{label}"
                        sample_root.mkdir()
                        frame = output.parent / f"{output.stem}-{list(programs).index(label)}.png" if trial == 0 else None
                        observation = sample(programs[label], display, sample_root, environment, args.settle, frame)
                        result["programs"][label]["samples"].append(observation)
                        result["order"].append(label)
                        print(json.dumps(dict(program=label, trial=trial, **observation)), flush=True)
            finally:
                os.close(read_fd)
                stop(display_host)
    result["load_after"] = os.getloadavg()
    for label, program in result["programs"].items():
        program["metrics"] = {}
        for key in ("first_nonuniform_frame_ns", "idle_rss_bytes", "observed_peak_rss_bytes"):
            values = [value[key] for value in program["samples"]]
            excluded = []
            if len(values) >= 4:
                q1, _, q3 = statistics.quantiles(values, n=4, method="inclusive")
                spread = q3 - q1
                excluded = [index for index, value in enumerate(values)
                            if value < q1 - 1.5 * spread or value > q3 + 1.5 * spread]
            retained = [value for index, value in enumerate(values) if index not in excluded]
            program["metrics"][key] = dict(median=statistics.median(retained), excluded_indices=excluded,
                                           rule="symmetric 1.5xIQR, inclusive interpolated quartiles")
        program["medians"] = {key: value["median"] for key, value in program["metrics"].items()}
        print(label, json.dumps(program["medians"]))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()
