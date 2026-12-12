#!/usr/bin/env python3
"""Compare the same main.lua in stock LÖVE 11.5 and the current ZX runner."""

import argparse
from datetime import datetime, timezone
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys
import tempfile
import zipfile


HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE / "main.lua"
PAIRS = 4
SAMPLES = 5


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def revision(repo, paths):
    def git(*args):
        return subprocess.check_output(["git", *args], cwd=repo, text=True).strip()

    return {
        "base": git("rev-parse", "HEAD"),
        "modified": bool(git("status", "--porcelain", "--", *paths)),
    }


def parse(text, save_root):
    records = {}
    info = {}
    count = None
    isolated = False
    for line in text.splitlines():
        tag, *fields = line.split("\t")
        if tag == "SAVE":
            isolated = Path(fields[0]).resolve().is_relative_to(save_root.resolve())
        elif tag in ("RENDERER", "VERSION", "ENGINE"):
            info[tag.lower()] = fields
        elif tag == "FINISHED":
            count = int(fields[0])
        elif tag in ("RESULT", "ERROR"):
            group, name, work, *values = fields
            key = (group, name, work)
            if key in records:
                raise ValueError(f"Duplicate result for {name}")
            if tag == "ERROR":
                records[key] = {"error": " ".join(values)}
            else:
                times = list(map(float, values))
                if len(times) != SAMPLES or not all(math.isfinite(t) and t > 0 for t in times):
                    raise ValueError(f"Invalid samples for {name}")
                records[key] = {"ms": times}
    if not isolated:
        raise ValueError("Save directory is outside the temporary benchmark folder")
    if not records or len(records) != count or len(info) != 3:
        raise ValueError(f"Incomplete game output\n{text[-1000:]}")
    return info, records


def measure(folder, love):
    archive = folder / "comparison.love"
    image = folder / "comparison.zx"
    with zipfile.ZipFile(archive, "w") as game:
        game.writestr("main.lua", SOURCE.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    subprocess.run(["./ziran", "build", SOURCE, "--target", "zx", "-o", image],
                   cwd=ROOT, check=True, timeout=180)
    commands = {"love": [love, archive], "zx": [ROOT / "ziran", "run", image]}
    machines = {}
    rows = {}
    binaries = None
    for pair in range(PAIRS):
        order = ("love", "zx") if pair % 2 == 0 else ("zx", "love")
        for runtime in order:
            print(f"Pair {pair + 1}/{PAIRS} .{runtime}", flush=True)
            save_root = folder / f"save-{pair}-{runtime}"
            env = dict(os.environ, XDG_DATA_HOME=str(save_root))
            output = subprocess.check_output(commands[runtime], cwd=ROOT, env=env,
                                             timeout=180, text=True)
            info, records = parse(output, save_root)
            if machines.setdefault(runtime, info) != info:
                raise ValueError(f"Runtime changed during measurement: {runtime}")
            if runtime == "love" and info["version"][:2] != ["11", "5"]:
                raise ValueError("This comparison requires stock LÖVE 11.5")
            if runtime == "zx":
                current = {name: sha(ROOT / "build" / name) for name in ("ziran-run", "ziran-compile")}
                if binaries and binaries != current:
                    raise ValueError("Ziran binaries changed during measurement")
                binaries = current
            if rows and list(rows) != list(records):
                raise ValueError("The runtime workload lists differ")
            for key, result in records.items():
                rows.setdefault(key, {"love": [], "zx": []})[runtime].append(result)
    if machines["love"]["renderer"][-1] != machines["zx"]["renderer"][-1]:
        raise ValueError("Different rendering devices")
    return {
        "runtimes": machines,
        "filesystem": subprocess.check_output(
            ["stat", "-f", "-c", "%T", folder], text=True
        ).strip(),
        "sha256": {"main.lua": sha(SOURCE), "love": sha(Path(love)), "run.py": sha(Path(__file__)), "comparison.zx": sha(image), **binaries},
        "workloads": [dict(group=group, name=name, work=work, **results)
                      for (group, name, work), results in rows.items()],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    love = shutil.which(os.environ.get("LOVE", "love"))
    if not love:
        parser.error("Install LÖVE 11.5 or set LOVE to its executable")
    if os.getenv("HARMONY_DESKTOP_RECOVERY") != "0" or not os.getenv("DISPLAY"):
        parser.error("Run under private Xvfb as shown in README.md")
    os.environ.update(ALSOFT_DRIVERS="null", LIBGL_ALWAYS_SOFTWARE="1", LP_NUM_THREADS="2")
    cpu = next(line.split(":", 1)[1].strip() for line in Path("/proc/cpuinfo").read_text().splitlines()
               if line.startswith("model name"))
    report = {
        "measured": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "cpu": cpu, "system": platform.system() + " " + platform.release(),
        "pairs": PAIRS, "samples": SAMPLES, "warmups": 2,
        "ziran": revision(ROOT, ["Makefile", "src", "ziran", "modules/love"]),
        "module": revision(ROOT / "modules/love", ["."]),
    }
    source_hash = sha(SOURCE)
    with tempfile.TemporaryDirectory(prefix="ziran-love-bench-") as folder:
        report.update(measure(Path(folder), love))
    if sha(SOURCE) != source_hash or revision(ROOT / "modules/love", ["."]) != report["module"]:
        raise ValueError("Benchmark or LÖVE provider changed during measurement")
    errors = 0
    for row in report["workloads"]:
        times = []
        for key in ("love", "zx"):
            attempts = row[key]
            if any("error" in batch for batch in attempts):
                errors += 1
                times.append(next(batch["error"] for batch in attempts if "error" in batch))
            else:
                times.append(f"{statistics.median(t for batch in attempts for t in batch['ms']):.4f} ms")
        print(f"{row['name']:22} .love {times[0]}  .zx {times[1]}")
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    return int(errors > 0)


if __name__ == "__main__":
    sys.exit(main())
