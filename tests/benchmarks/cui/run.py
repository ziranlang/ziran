#!/usr/bin/env python3
"""Time matching CUI surfaces and verify every rendered frame before publication."""

import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import statistics
import subprocess
import tempfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MODULE = ROOT / "modules/cui"
ORDER = ("cui", "zx", "cui", "zx")
WARMUPS, SAMPLES, FRAMES = 2, 5, 8
SCENES = {
    "counter": ("Controls", "Button activation", "Four pointer presses and releases with a live count"),
    "buttons": ("Controls", "Button grid", "Move the active track across 16 buttons in four rows"),
    "sliders": ("Controls", "Mixer", "Update six sliders at different levels"),
    "labels": ("Text", "Channel monitor", "Update 12 frequency labels under a heading"),
    "fields": ("Text", "Session notes", "Replace single-line and multiline field values"),
    "short": ("Charts", "Short signal", "Generate and plot 32 points per frame"),
    "long": ("Charts", "Long signal", "Generate and plot 256 points per frame"),
    "theme": ("Dashboard", "Theme switch", "Alternate light and dark with controls and a 32-point chart"),
}


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def revision(repo, *paths):
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=repo, text=True).strip()

    return {
        "base": git("rev-parse", "HEAD"),
        "modified": bool(git("status", "--porcelain", "--", *paths)),
    }


def build(folder):
    image = folder / "scenes.zx"
    driver = folder / "driver"
    cc = os.environ.get("CC", "cc")
    subprocess.run(["./ziran", "build", HERE / "scenes.ts", "--target", "zx", "-o", image],
                   cwd=ROOT, check=True, timeout=240)
    compiler = ROOT / os.environ.get("BUILD_DIR", "build") / "ziran-compile"
    hashes = {"ziran-compile": sha(compiler), image.name: sha(image)}
    subprocess.run(["make", "-s", "-f", HERE / "Makefile", "cui-driver", f"OUTPUT={driver}",
                    f"CC={cc}"], cwd=ROOT, check=True, timeout=240)
    hashes[driver.name] = sha(driver)
    return driver, image, hashes


def measure(driver, image, scene, batches):
    frames = batches * FRAMES
    command = [driver, scene, str(frames)]
    if image:
        command.append(image)
    lines = subprocess.check_output(command, cwd=ROOT, text=True, timeout=60).splitlines()
    if len(lines) != frames + 2 or lines[0] != "640 480":
        raise ValueError(f"Incomplete run or incorrect viewport for {scene}")
    times, hashes = [], []
    for index, line in enumerate(lines[1:]):
        name, frame, ns, digest = line.split()
        if name != scene or int(frame) != index or int(ns) <= 0 or not re.fullmatch("[0-9a-f]{64}", digest):
            raise ValueError(f"Invalid frame {index} for {scene}: {line}")
        if hashes and digest == hashes[-1]:
            raise ValueError(f"Unchanged image for {scene} at frame {index}")
        hashes.append(digest)
        if index > 0:
            times.append(int(ns))
    ms = [sum(times[i:i + FRAMES]) / 1_000_000 for i in range(0, frames, FRAMES)]
    return ms[WARMUPS:], hashes


def run(folder, parity_only):
    sources = [HERE / name for name in ("Makefile", "driver.c", "scenes.ts", "run", "run.py")]
    hashes = {source.name: sha(source) for source in sources}
    module = revision(MODULE, ".")
    ziran = revision(ROOT, "src/zx", "src/compiler", "Makefile", "ziran", "tools/compiler-cache.py",
                     "tools/runner/sources.py", "tests/benchmarks/cui")
    driver, image, binaries = build(folder)
    measured = datetime.now(timezone.utc).isoformat(timespec="seconds")
    workloads = []
    order = ORDER[:1] if parity_only else ORDER
    for scene, (group, name, work) in SCENES.items():
        row = dict(group=group, name=name, work=f"{FRAMES} frames · {work}", zx=[], cui=[])
        reference = None
        for pair, first in enumerate(order, start=1):
            for runtime in (("cui", "zx") if first == "cui" else ("zx", "cui")):
                ms, frames = measure(driver, image if runtime == "zx" else None, scene,
                                     1 if parity_only else WARMUPS + SAMPLES)
                if reference is None:
                    reference = frames
                for index, digest in enumerate(frames):
                    if digest != reference[index]:
                        raise ValueError(f"{scene} pair {pair} {runtime}: RGBA mismatch at frame {index}")
                row[runtime].append({"ms": ms})
        # One verified sequence covers all pairs, including layout and warmups.
        row["rgbaSha256"] = reference
        workloads.append(row)
        message = f"{name}: {len(reference)} matching frames"
        if not parity_only:
            for runtime in ("zx", "cui"):
                median = statistics.median(t for batch in row[runtime] for t in batch["ms"])
                message += f"  {runtime} {median:.4f} ms"
        print(message, flush=True)
    if any(hashes[path.name] != sha(path) for path in sources) or revision(MODULE, ".") != module:
        raise ValueError("CUI module or benchmark changed during measurement")
    if parity_only:
        return
    cpu = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
               if line.startswith("model name"))
    upstream = re.search(r"/tree/([0-9a-f]{40})", (MODULE / "UPSTREAM.md").read_text()).group(1)
    return {
        "measured": measured, "cpu": cpu, "system": platform.system() + " " + platform.release(),
        "pairs": len(ORDER), "samples": SAMPLES, "warmups": WARMUPS, "framesPerBatch": FRAMES,
        "viewport": {"width": 640, "height": 480}, "renderer": "CUI software · incremental RGBA · 1 thread",
        "clock": "CLOCK_MONOTONIC", "firstInPair": ORDER,
        "cc": subprocess.check_output([os.environ.get("CC", "cc"), "--version"], text=True).splitlines()[0],
        "ziran": ziran, "module": module, "upstream": upstream,
        "sha256": {**hashes, **binaries}, "workloads": workloads,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--json", "--output", type=Path, help="Write a full report after validation")
    mode.add_argument("--parity-only", action="store_true", help="Check one batch without saving timings")
    args = parser.parse_args()
    if os.getenv("HARMONY_DESKTOP_RECOVERY") != "0" or not os.getenv("DISPLAY"):
        parser.error("Use the private Xvfb launcher (npm run bench:cui)")
    with tempfile.TemporaryDirectory(prefix="ziran-cui-") as folder:
        report = run(Path(folder), args.parity_only)
    if args.json:
        args.json.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
