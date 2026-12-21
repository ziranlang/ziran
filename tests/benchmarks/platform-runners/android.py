#!/usr/bin/env python3
"""Measure a freshly installed app; require the exact portable image in its APK."""

import argparse
import csv
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import time
import zipfile


def sha(stream):
    digest = hashlib.sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        digest.update(chunk)
    return digest.hexdigest()


def frame_costs(text):
    costs = []
    for section in text.split("---PROFILEDATA---")[1::2]:
        rows = csv.DictReader(io.StringIO(section.strip()))
        for row in rows:
            if row.get("Flags") != "0":
                continue
            begin = int(row["IntendedVsync"])
            end = int(row["FrameCompleted"])
            if 0 < begin < end < 2**63 - 1:
                costs.append((end - begin) / 1e6)
    return costs


def native_frame_costs(text):
    frames = re.findall(r"^ZX_FRAME\t(\d+)\t(\d+)\t(-?\d+)$", text, re.M)
    if not frames or any(int(status) != 1 or not 0 < int(begin) < int(end)
                         for begin, end, status in frames):
        raise RuntimeError("Missing or failed native render timing")
    return [(int(end) - int(begin)) / 1e6 for begin, end, _ in frames]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--serial", required=True, help="Endpoint resolved by devices")
    parser.add_argument("--physical-serial", required=True)
    parser.add_argument("--apk", type=Path, required=True)
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--package", required=True)
    parser.add_argument("--activity", default="com.ziran.app.ZxActivity")
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--seconds", type=float, default=5)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.runs < 1 or not 1 <= args.seconds <= 30:
        parser.error("Use at least one run and a 1–30 second frame window")
    if not re.fullmatch(r"[a-zA-Z][\w]*(?:\.[a-zA-Z][\w]*)+", args.package):
        parser.error("Use an Android application package identifier")

    failures = []

    def adb(*arguments):
        command = ["adb", "-s", args.serial, *arguments]
        try:
            return subprocess.check_output(command, text=True,
                                           stderr=subprocess.STDOUT,
                                           timeout=120).strip()
        except subprocess.CalledProcessError as error:
            failures.append({"command": command, "returncode": error.returncode,
                             "output": error.output})
            raise
        except subprocess.TimeoutExpired as error:
            output = error.output or ""
            if isinstance(output, bytes):
                output = output.decode(errors="replace")
            failures.append({"command": command, "timeout_seconds": error.timeout,
                             "output": output})
            raise

    report = {"package": args.package, "requested_physical_serial": args.physical_serial,
              "measured": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
              "startup_metric": "am start -W TotalTime; warm filesystem, fresh process",
              "native_frame_metric": "native render-thread wall time through EGL present submission; excludes app/layout, queue wait and scanout",
              "ui_frame_metric": "UI-thread FrameCompleted minus IntendedVsync; does not measure the SurfaceView renderer",
              "samples": [], "command_failures": failures, "passed": False}
    if args.output.exists():
        previous = json.loads(args.output.read_text())
        report["prior_attempts"] = previous.pop("prior_attempts", []) + [previous]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    try:
        physical = adb("shell", "getprop", "ro.serialno")
        report["physical_serial"] = physical
        if physical != args.physical_serial:
            raise RuntimeError("Device physical serial differs from resolved inventory")
        with args.image.open("rb") as stream:
            report["image_sha256"] = image_sha = sha(stream)
        with zipfile.ZipFile(args.apk) as apk, apk.open("assets/app.zx") as stream:
            if sha(stream) != image_sha:
                raise RuntimeError("APK does not contain the measured portable image")
        with args.apk.open("rb") as stream:
            report["apk_sha256"] = apk_sha = sha(stream)
        for field, prop in (("model", "ro.product.model"),
                            ("abi", "ro.product.cpu.abi"),
                            ("android", "ro.build.version.release")):
            report[field] = adb("shell", "getprop", prop)
        report["install"] = adb("install", "-r", "-t", str(args.apk.resolve()))
        paths = adb("shell", "pm", "path", args.package).splitlines()
        installed = next(line.removeprefix("package:") for line in paths
                         if line.endswith("/base.apk"))
        installed_sha = adb("shell", "sha256sum", installed).split()[0]
        if installed_sha != apk_sha:
            raise RuntimeError("Installed APK digest differs from measured build")
        report["installed_apk_sha256"] = installed_sha
        for _ in range(args.runs):
            adb("shell", "am", "force-stop", args.package)
            adb("shell", "dumpsys", "gfxinfo", args.package, "reset")
            sample = {}
            report["samples"].append(sample)
            sample["am_start_raw"] = adb("shell", "am", "start", "-W", "-n",
                                         args.package + "/" + args.activity)
            match = re.search(r"^TotalTime:\s*(\d+)$", sample["am_start_raw"], re.M)
            if not match or "Status: ok" not in sample["am_start_raw"]:
                raise RuntimeError("App launch did not produce successful startup timing")
            sample["startup_ms"] = int(match[1])
            sample["pid"] = pid = adb("shell", "pidof", args.package)
            if not pid.isdecimal():
                raise RuntimeError("Expected one running application process")
            time.sleep(args.seconds)
            sample["native_startup_raw"] = adb("logcat", "-d", "--pid=" + pid,
                                                 "-v", "raw", "ZXStartup:I", "*:S")
            sample["native_frames_raw"] = adb("logcat", "-d", "--pid=" + pid,
                                                "-v", "raw", "ZX_FRAME:I", "*:S")
            sample["render_present_wall_ms"] = native_frame_costs(sample["native_frames_raw"])
            sample["gfxinfo_raw"] = adb("shell", "dumpsys", "gfxinfo", args.package,
                                        "framestats")
            sample["ui_frame_cost_ms"] = frame_costs(sample["gfxinfo_raw"])
        report["passed"] = True
    except Exception as error:
        report["error"] = str(error)
        raise
    finally:
        args.output.write_text(json.dumps(report, indent=2) + "\n")
        print(args.output)


if __name__ == "__main__":
    main()
