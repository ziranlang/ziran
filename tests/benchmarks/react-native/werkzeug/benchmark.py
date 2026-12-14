"""Measure both builds of a Werkzeug screen on an explicitly selected phone."""

import argparse
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import time

from validate import verify_result
from compare import (
    ACTIVITY,
    TOOLS,
    BUILD,
    adb,
    capture,
    launch,
    package_name,
    require_focus,
)


def number(pattern, text):
    match = re.search(pattern, text, re.MULTILINE)
    if not match:
        raise RuntimeError(f"Android did not report {pattern}")
    return int(match[1])


def frame_phases(stats):
    phases = {
        "animation": ("AnimationStart", "PerformTraversalsStart"),
        "draw": ("DrawStart", "SyncQueued"),
    }
    samples = {name: [] for name in phases}
    fields = []
    for line in stats.splitlines():
        if line.startswith("Flags,"):
            fields = line.split(",")
        if fields and line.startswith("0,"):
            row = dict(zip(fields, line.split(",")))
            for name, (start, end) in phases.items():
                elapsed = (int(row[end]) - int(row[start])) / 1e6
                if 0 <= elapsed < 60000:
                    samples[name].append(elapsed)
    return {
        name + "_p50_ms": round(median(values), 2)
        for name, values in samples.items()
        if values
    }


def benchmark(serial, output, runs, tool):
    def shell(*args):
        return adb(serial, "shell", *args)

    if not serial or shell("getprop", "ro.serialno") != serial:
        raise ValueError("Set ANDROID_SERIAL to the USB device serial")
    size = shell("wm", "size").split()[-1]
    density = shell("wm", "density").split()[-1]
    if (size, density) != ("720x1560", "280"):
        raise ValueError("Key positions require a 720x1560 portrait screen at 280 dpi")
    if runs < 2 or runs % 2:
        raise ValueError("Use an even number of runs for alternating order")
    output.mkdir(parents=True, exist_ok=True)
    report = {
        "tool": tool,
        "model": shell("getprop", "ro.product.model"),
        "sdk": shell("getprop", "ro.build.version.sdk"),
        "packages": {},
    }
    for runtime in ACTIVITY:
        digest = launch(serial, runtime, tool)
        time.sleep(2)
        require_focus(serial, runtime, tool)
        apk = BUILD / f"{tool}-{runtime}.apk"
        report["packages"][runtime] = {
            "sha256": digest,
            "bytes": apk.stat().st_size,
            "runs": [],
        }
    for n in range(runs):
        for runtime in list(ACTIVITY) if n % 2 == 0 else reversed(ACTIVITY):
            pkg = package_name(runtime, tool)
            data = shell("am", "start", "-S", "-W", "-n", pkg + "/" + ACTIVITY[runtime])
            if "Status: ok" not in data:
                raise RuntimeError(data)
            time.sleep(6 if tool == "taskmgr" else 2)
            require_focus(serial, runtime, tool)
            entry = {
                "launch_ms": number(r"TotalTime: (\d+)", data),
                "pss_kib": number(
                    r"^\s*TOTAL(?: PSS:)?\s+(\d+)", shell("dumpsys", "meminfo", pkg)
                ),
            }
            shell("dumpsys", "gfxinfo", pkg, "reset")
            # Task Manager visits both tabs, returns to Processes and sorts by PID.
            # Calculator enters 2 + 3 =. Frame times exclude input delivery.
            taps = {
                "taskmgr": [(360, 190), (594, 190), (110, 190), (390, 505)],
                "calculator": [(276, 872), (614, 872), (443, 872), (615, 1008)],
                "clock": [(450, 1390), (360, 1245), (260, 1245), (465, 1245)],
            }[tool]
            for x, y in taps:
                require_focus(serial, runtime, tool)
                shell("input", "tap", str(x), str(y))
                time.sleep(0.32)
            stats = shell("dumpsys", "gfxinfo", pkg, "framestats")
            entry.update(frame_phases(stats))
            entry.update(
                frames=number(r"Total frames rendered: (\d+)", stats),
                janky=number(r"Janky frames: (\d+)", stats),
                frame_p50_ms=number(r"50th percentile: (\d+)ms", stats),
            )
            if not entry["frames"]:
                raise RuntimeError(f"No recorded frames for {pkg}")
            report["packages"][runtime]["runs"].append(entry)
            capture(serial, runtime, output / f"{n}-{runtime}.png", tool)
            entry.update(verify_result(output / f"{n}-{runtime}.png", tool))
            print(runtime, entry, flush=True)
        result = {"taskmgr": "pid", "calculator": "sum", "clock": "reset"}[tool]
        subprocess.run(
            [
                "montage",
                output / f"{n}-react.png",
                output / f"{n}-zx.png",
                "-tile",
                "2x1",
                "-geometry",
                "360x780+2+0",
                output / f"{result}-{n}.png",
            ],
            check=True,
        )
    for name, pkg in report["packages"].items():
        pkg["median"] = {
            key: median(item[key] for item in pkg["runs"])
            for key in ("launch_ms", "pss_kib", "frame_p50_ms")
        }
        print(name, pkg["median"])
    (output / "measurements.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--runs", type=int, default=4)
    parser.add_argument("--tool", choices=TOOLS, default="calculator")
    options = parser.parse_args()
    benchmark(os.getenv("ANDROID_SERIAL"), options.output, options.runs, options.tool)
