#!/usr/bin/env python3
"""Build and compare two verified Android grids on one development device."""

import argparse
from contextlib import ExitStack
from datetime import datetime, timezone
import hashlib
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
PACKAGE = "org.ziranlang.grid."
PATTERNS = [
    ("Selection", "Single cell", 1),
    ("Selection", "Row", 12),
    ("Selection", "Column", 12),
    ("Selection", "Diagonal", 12),
    ("Patterns", "Border", 44),
    ("Patterns", "Checkerboard", 72),
    ("Patterns", "Stripes", 72),
    ("Patterns", "Entire grid", 144),
]


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def adb(*args):
    return subprocess.check_output(
        ["adb", "-s", os.environ["ANDROID_SERIAL"], *args], text=True, timeout=120
    ).strip()


def uninstall(package):
    if "Success" not in adb("uninstall", package).splitlines():
        raise RuntimeError("Uninstall failed for " + package)
    if "package:" + package in adb("shell", "pm", "list", "packages", "-u", package).splitlines():
        raise RuntimeError("Benchmark data remains for " + package)


def measure(folder):
    names = ["react", "zx", "react.probe", "zx.probe"]
    if adb("shell", "pm", "list", "packages", "-u", PACKAGE):
        raise ValueError("A benchmark package or its data already exists")
    rows = [
        dict(
            group=group,
            name=name,
            work=f"{cells} of 144 cells selected",
            react=[],
            zx=[],
        )
        for group, name, cells in PATTERNS
    ]
    with ExitStack() as installed:
        for name in names:
            if "Success" not in adb("install", "-t", folder / (name + ".apk")):
                raise RuntimeError("Install failed for " + name)
            installed.callback(uninstall, PACKAGE + name)
        for pair in range(4):
            for runtime in ("react", "zx") if pair % 2 == 0 else ("zx", "react"):
                print(f"Pair {pair + 1}/4 {runtime}", flush=True)
                target = PACKAGE + runtime
                adb("shell", "am", "force-stop", target)
                result = adb(
                    "shell",
                    "am",
                    "instrument",
                    "-w",
                    target + ".probe/" + PACKAGE + "GridProbe",
                )
                match = re.search(
                    r"^INSTRUMENTATION_RESULT: samples=(.*)$", result, re.M
                )
                if not match or "INSTRUMENTATION_CODE: -1" not in result:
                    raise RuntimeError(result[-1000:])
                times = [float(value) for value in match[1].split()]
                if len(times) != 5 * len(rows) or not all(
                    math.isfinite(t) and t > 0 for t in times
                ):
                    raise ValueError("Incomplete samples")
                for index, row in enumerate(rows):
                    row[runtime].append({"ms": times[index * 5 : index * 5 + 5]})
    return rows


def run(folder):
    def prop(key):
        return adb("shell", "getprop", "ro." + key)

    abi = prop("product.cpu.abi")
    paths = ["src", "android", "Makefile", "ziran"]
    report = {
        "device": prop("product.model"),
        "abi": abi,
        "system": "Android " + prop("build.version.release"),
        "pairs": 4,
        "samples": 5,
        "warmups": 2,
        "ziran": {
            "base": subprocess.check_output(
                ["git", "rev-parse", "HEAD"], cwd=ROOT, text=True
            ).strip(),
            "modified": bool(
                subprocess.check_output(
                    ["git", "status", "--porcelain", "--", *paths], cwd=ROOT
                )
            ),
        },
    }
    subprocess.run([HERE / "build.sh", abi], cwd=folder, check=True)
    subprocess.run([HERE / "probe.sh"], cwd=folder, check=True)
    packages = folder / "package/template/node_modules"
    report["runtimes"] = {
        p: json.loads((packages / p / "package.json").read_text())["version"]
        for p in ("react-native", "react", "hermes-compiler")
    }
    inputs = [
        *folder.glob("*.apk"),
        *HERE.glob("*.ts*"),
        *HERE.glob("*.java"),
        *HERE.glob("*.sh"),
    ]
    report["sha256"] = {p.name: digest(p) for p in sorted(inputs)}
    report["measured"] = datetime.now(timezone.utc).isoformat(timespec="seconds")
    report["workloads"] = measure(folder)
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if not os.getenv("ANDROID_SERIAL"):
        parser.error("Set ANDROID_SERIAL to the development device")
    with tempfile.TemporaryDirectory(prefix="zx-grid-") as tmp:
        report = run(Path(tmp))
    args.output.write_text(json.dumps(report, indent=2) + "\n")
