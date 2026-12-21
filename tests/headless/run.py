#!/usr/bin/env python3
"""Build headless hosts and retain dependency evidence, including failures."""

import argparse
import ctypes.util
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import time

ROOT = Path(__file__).resolve().parents[2]
DISPLAY_LIBRARY = re.compile(
    r"\blib(?:X\w*|xcb[\w-]*|wayland[\w-]*|EGL|GL\w*|gtk-[\w.-]*|gdk-[\w.-]*)[.-]"
)


def digest(path):
    value = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(1024 * 1024), b""):
            value.update(chunk)
    return value.hexdigest()


def command(arguments):
    started = time.monotonic()
    result = subprocess.run(arguments, cwd=ROOT, text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return {"command": arguments, "returncode": result.returncode,
            "seconds": time.monotonic() - started, "output": result.stdout}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--require-display-free-host", action="store_true")
    args = parser.parse_args()
    build = args.build_dir.resolve()
    if not build.is_relative_to(ROOT / "build"):
        parser.error("Use a private BUILD_DIR inside this checkout's build/")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    revision = command(["git", "rev-parse", "HEAD"])["output"].strip()
    present = {name: found for name in
               ("X11", "Xft", "Xrender", "Xrandr", "xcb", "wayland-client",
                "wayland-server", "EGL", "GL", "gtk-3", "gdk-3")
               if (found := ctypes.util.find_library(name))}
    report = {"revision": revision, "host": platform.node(),
              "measured": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
              "working_tree": command(["git", "status", "--short"])["output"],
              "platform": platform.platform(), "arch": platform.machine(),
              "display_libraries_on_host": present,
              "display_free_host": not present,
              "require_display_free_host": args.require_display_free_host,
              "steps": [], "artifacts": [], "passed": False}
    if args.output.exists():
        previous = json.loads(args.output.read_text())
        report["prior_attempts"] = previous.pop("prior_attempts", []) + [previous]
    try:
        targets = [str(build / name) for name in
                   ("zx-core", "ziran-run", "ziran-compile", "zx-data.so")]
        step = command(["make", "-j1", "BUILD_DIR=" + str(build), *targets])
        report["steps"].append(step)
        if step["returncode"]:
            return 1
        valid = True
        for target in targets:
            path = Path(target)
            step = command(["ldd", target])
            report["steps"].append(step)
            forbidden = DISPLAY_LIBRARY.findall(step["output"])
            valid &= step["returncode"] == 0 and not forbidden
            report["artifacts"].append({"path": target,
                                        "sha256": digest(path),
                                        "display_dependencies": forbidden})
        report["passed"] = bool(valid and
                                (not args.require_display_free_host or not present))
        return 0 if report["passed"] else 1
    finally:
        args.output.write_text(json.dumps(report, indent=2) + "\n")
        print(args.output)
        print("PASS" if report["passed"] else "FAIL: see recorded build/dependency evidence")


if __name__ == "__main__":
    raise SystemExit(main())
