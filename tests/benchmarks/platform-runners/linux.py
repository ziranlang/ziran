#!/usr/bin/env python3
"""Run an exact packaged image on a private display and retain render samples."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile
import time

from Xlib import X, display, protocol

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "gui"))
from session import Xvfb


def digest(path):
    value = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            value.update(chunk)
    return value.hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--config", type=Path, required=True)
    parser.add_argument("--title", required=True)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--seconds", type=float, default=5)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--snapshot", type=Path)
    parser.add_argument("--profile", action="store_true",
                        help="Diagnostic run with entered app/module body traces")
    args = parser.parse_args()
    temp_root = os.environ.get("TMPDIR")
    if not temp_root or not Path(temp_root).is_dir() or not os.access(temp_root, os.W_OK):
        raise RuntimeError("TMPDIR must name an existing writable temporary directory")
    if args.runs < 1 or not 1 <= args.seconds <= 30:
        parser.error("Use at least one run and a 1–30 second frame window")
    config_path = args.config.resolve()
    config = json.loads(config_path.read_text())
    package = config_path.parent
    image_sha = digest(args.image)
    if digest(package / config["image"]) != image_sha:
        raise RuntimeError("Packaged image differs from requested portable image")
    runner = package / "ziran-ui"
    report = {"image_sha256": image_sha, "runner_sha256": digest(runner),
              "host": platform.node(), "platform": platform.platform(),
              "arch": platform.machine(), "launch_config": config,
              "measured": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
              "diagnostic_profile": args.profile,
              "startup_metric": "process launch to first completed native GPU render/present call",
              "frame_metric": "GPU render-thread wall time through present submission; excludes app/layout, queue wait and scanout",
              "samples": [], "passed": False}
    if args.output.exists():
        previous = json.loads(args.output.read_text())
        report["prior_attempts"] = previous.pop("prior_attempts", []) + [previous]
    report["providers"] = [({"external": entry["external"]}
                            if "external" in entry else
                            {"name": entry["name"], "path": entry["path"],
                             "sha256": digest(package / entry["path"])})
                           for entry in config.get("libraries", [])]
    if "aot" in config:
        report["aot_sha256"] = digest(package / config["aot"])
    for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
        os.environ.pop(name, None)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    try:
        for index in range(args.runs):
            sample = {}
            report["samples"].append(sample)
            private = Xvfb(Xvfb.free_index())
            process = None
            connection = None
            try:
                with tempfile.TemporaryDirectory(dir=temp_root) as temporary:
                    work = Path(temporary)
                    env = dict(os.environ, DISPLAY=private.display_name,
                               HARMONY_DESKTOP_RECOVERY="0", LIBGL_ALWAYS_SOFTWARE="1",
                               EGL_PLATFORM="x11", ZIRAN_FRAME_TIMING="1",
                               XDG_DATA_HOME=str(work / "data"),
                               XDG_CONFIG_HOME=str(work / "config"),
                               XDG_CACHE_HOME=str(work / "cache"))
                    for name in ("ZIRAN_EXECUTION_PROFILE", "ZIRAN_MODULE_PROFILE",
                                 "ZIRAN_CPU_PROFILE", "ZIRAN_ZX01_JIT", "ZIRAN_ZX01_TRAIN"):
                        env.pop(name, None)
                    if args.profile:
                        env["ZIRAN_EXECUTION_PROFILE"] = str(work / "execution.tsv")
                        env["ZIRAN_MODULE_PROFILE"] = str(work / "modules.tsv")
                    with tempfile.TemporaryFile(dir=temporary) as output:
                        try:
                            sample["launch_monotonic_ns"] = time.monotonic_ns()
                            process = subprocess.Popen([runner, "--config", config_path],
                                                       cwd=package, env=env, stdout=output,
                                                       stderr=subprocess.STDOUT)
                            time.sleep(args.seconds)
                            if process.poll() is not None:
                                raise RuntimeError("Application exited before observation ended")
                            connection = display.Display(private.display_name)
                            windows = [window for window in connection.screen().root.query_tree().children
                                       if window.get_attributes().map_state == X.IsViewable
                                       and window.get_wm_name() == args.title]
                            if len(windows) != 1:
                                raise RuntimeError("Expected one mapped application window")
                            window = windows[0]
                            sample["window"] = {"title": window.get_wm_name(),
                                                "width": window.get_geometry().width,
                                                "height": window.get_geometry().height}
                            if args.snapshot and index == 0:
                                from PIL import Image
                                geometry = window.get_geometry()
                                pixels = window.get_image(0, 0, geometry.width, geometry.height,
                                                          X.ZPixmap, 0xffffffff)
                                args.snapshot.parent.mkdir(parents=True, exist_ok=True)
                                Image.frombytes("RGB", (geometry.width, geometry.height),
                                                pixels.data, "raw", "BGRX").save(args.snapshot)
                            close = protocol.event.ClientMessage(
                                window=window, client_type=connection.intern_atom("WM_PROTOCOLS"),
                                data=(32, [connection.intern_atom("WM_DELETE_WINDOW"), 0, 0, 0, 0]))
                            window.send_event(close)
                            connection.flush()
                            sample["returncode"] = process.wait(timeout=10)
                            output.seek(0)
                            sample["process_output_raw"] = output.read().decode(errors="replace")
                            frames = re.findall(r"^ZX_FRAME\t(\d+)\t(\d+)\t(-?\d+)$",
                                                sample["process_output_raw"], re.M)
                            if not frames or any(int(status) < 0 or not 0 < int(begin) < int(end)
                                                 for begin, end, status in frames):
                                raise RuntimeError("Missing or failed native render timing")
                            sample["startup_ms"] = (int(frames[0][1]) - sample["launch_monotonic_ns"]) / 1e6
                            sample["render_present_wall_ms"] = [(int(end) - int(begin)) / 1e6
                                                               for begin, end, _ in frames]
                            if args.profile:
                                for name in ("execution", "modules"):
                                    sample[name + "_raw"] = (work / (name + ".tsv")).read_text()
                            if sample["returncode"] != 0 or sample["startup_ms"] <= 0:
                                raise RuntimeError("Application did not complete successfully")
                        finally:
                            if process is not None and process.poll() is None:
                                process.kill()
                                process.wait()
                            sample["returncode"] = process.returncode if process is not None else None
                            output.seek(0)
                            sample["process_output_raw"] = output.read().decode(errors="replace")
            finally:
                if process is not None and process.poll() is None:
                    process.kill()
                    process.wait()
                if connection is not None:
                    connection.close()
                private.close()
        report["passed"] = True
    except Exception as error:
        report["error"] = str(error)
        raise
    finally:
        args.output.write_text(json.dumps(report, indent=2) + "\n")
        print(args.output)


if __name__ == "__main__":
    main()
