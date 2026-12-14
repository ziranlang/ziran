"""Measure both independent Calculator packages on an explicitly selected phone."""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
import time

from compare import ACTIVITY, BUILD, adb, capture, launch, require_focus


def number(pattern, text):
    match = re.search(pattern, text, re.MULTILINE)
    if not match:
        raise RuntimeError(f"Android did not report {pattern}")
    return int(match[1])


def benchmark(serial, output, runs):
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
        "model": shell("getprop", "ro.product.model"),
        "sdk": shell("getprop", "ro.build.version.sdk"),
        "packages": {},
    }
    for runtime in ACTIVITY:
        launch(serial, runtime)
        time.sleep(2)
        require_focus(serial, runtime)
        apk = BUILD / f"calculator-{runtime}.apk"
        digest = hashlib.sha256(apk.read_bytes()).hexdigest()
        installed = shell(
            "pm", "path", f"org.ziranlang.werkzeug.{runtime}"
        ).removeprefix("package:")
        if shell("sha256sum", installed).split()[0] != digest:
            raise RuntimeError("Installed APK differs from local build")
        report["packages"][runtime] = {
            "sha256": digest,
            "bytes": apk.stat().st_size,
            "runs": [],
        }
    for n in range(runs):
        for runtime in list(ACTIVITY) if n % 2 == 0 else reversed(ACTIVITY):
            pkg = "org.ziranlang.werkzeug." + runtime
            data = shell("am", "start", "-S", "-W", "-n", pkg + "/" + ACTIVITY[runtime])
            if "Status: ok" not in data:
                raise RuntimeError(data)
            time.sleep(2)
            require_focus(serial, runtime)
            entry = {
                "launch_ms": number(r"TotalTime: (\d+)", data),
                "pss_kib": number(
                    r"^\s*TOTAL(?: PSS:)?\s+(\d+)", shell("dumpsys", "meminfo", pkg)
                ),
            }
            shell("dumpsys", "gfxinfo", pkg, "reset")
            # Input 2 + 3 =. Android gfxinfo counts frames, not end-to-end tap latency.
            for x, y in [(276, 872), (614, 872), (443, 872), (615, 1008)]:
                require_focus(serial, runtime)
                shell("input", "tap", str(x), str(y))
                time.sleep(0.32)
            stats = shell("dumpsys", "gfxinfo", pkg)
            entry.update(
                frames=number(r"Total frames rendered: (\d+)", stats),
                janky=number(r"Janky frames: (\d+)", stats),
                frame_p50_ms=number(r"50th percentile: (\d+)ms", stats),
            )
            if not entry["frames"]:
                raise RuntimeError(f"No recorded frames for {pkg}")
            report["packages"][runtime]["runs"].append(entry)
            capture(serial, runtime, output / f"{n}-{runtime}.png")
            print(runtime, entry, flush=True)
        subprocess.run(
            [
                "montage",
                output / f"{n}-react.png",
                output / f"{n}-zx.png",
                "-tile",
                "2x1",
                "-geometry",
                "360x780+2+0",
                output / f"sum-{n}.png",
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
    options = parser.parse_args()
    benchmark(os.getenv("ANDROID_SERIAL"), options.output, options.runs)
