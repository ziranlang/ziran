#!/usr/bin/env python3
"""Measure where the time of a C build and of a native build goes, stage by stage.

    python3 tests/benchmarks/gpu/stages.py --compiler build/ziran-compile -o stages.json

The programs are a small one, a middle one and Ziran's own compiler, all in C. `zx` is
the portable image. `native` starts from that image, with the C runtime already compiled
and nothing of the program: what a changed program costs. Values are medians in
milliseconds of wall time. The builds use a cache of their own, because the shared one
makes them wait while another build cleans it.
"""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "src/compiler/tools"))
import bootstrap  # noqa: E402

COMPILER_OPTIONS = ["-DZX_PORTABLE", "-D_GNU_SOURCE", "-DZX_NO_INTERPRETER", "-DZX_NO_ASYNC", "-Isrc",
                    "-include", "src/compiler/frontends/c99/include/zx/runtime.h",
                    "-DZIRAN_C_WHOLE_PROGRAM", "-DZIRAN_COMPILER_ZX", "-DZIRAN_WITHOUT_PYTHON"]
PROGRAMS = {
    "small": lambda: ["tests/benchmarks/gpu/hello.c"],
    "middle": lambda: ["examples/python-libs/main.c"],
    "large": lambda: [*map(str, bootstrap.sources(bootstrap.LANGUAGES)), *COMPILER_OPTIONS],
}
TIMINGS = re.compile(r"^native-(llvm|build): units=(\d+) reused=(\d+) .*?compile=([\d.]+)s link=([\d.]+)s", re.M)


def run(command, env):
    started = time.monotonic()
    done = subprocess.run([str(word) for word in command], cwd=ROOT, env=env, capture_output=True, text=True)
    elapsed = (time.monotonic() - started) * 1e3
    if done.returncode:
        sys.exit(f"{' '.join(str(word) for word in command)[:300]}\n{done.stderr[-3000:]}")
    return elapsed, done.stderr


def phases(stderr):
    """Return the compiler's own times, each without the phases inside it, and its counts."""
    report = next(json.loads(line) for line in stderr.splitlines() if line.startswith('{"compiler_profile"'))
    times, counts = {}, {}
    for record in report["records"]:
        if record["calls"]:
            times[record["phase"]] = times.get(record["phase"], 0) + record["self_ns"] / 1e6
        else:
            counts[record["phase"]] = counts.get(record["phase"], 0) + record["count"]
    times["other"] = report["unscoped_ns"] / 1e6
    return times, counts


def median(samples):
    names = {name for sample in samples for name in sample}
    return {name: round(statistics.median([sample.get(name, 0) for sample in samples]), 3) for name in sorted(names)}


def measure_zx(compiler, arguments, output, env, runs):
    samples, counts = [], {}
    # The first build fills the private cache and the system's file cache.
    for index in range(runs + 1):
        elapsed, stderr = run([compiler, "build", *arguments, "--target", "zx", "-o", output],
                              dict(env, ZIRAN_COMPILER_PROFILE="1"))
        times, counts = phases(stderr)
        if index:
            samples.append(dict(times, wall=elapsed))
    return {"stages": median(samples), "counts": counts, "bytes": output.stat().st_size, "runs": runs}


def measure_native(compiler, image, folder, cache, env, runs):
    env = dict(env, ZIRAN_BUILD_TIMINGS="1", ZIRAN_COMPILER_PROFILE="1")
    samples, output = [], folder / "program"
    for index in range(runs + 1):
        # The first build fills the private cache with the runtime and is not counted.
        for units in cache.glob("ziran/projects/*/compiler/native/llvm"):
            shutil.rmtree(units)
        # native-env finds the installed libraries, as `ziran` itself does for this target.
        elapsed, stderr = run(["sh", "tools/native-env", compiler, "build", image, "--target", "native", "-o", output], env)
        sample = {"wall": elapsed}
        for kind, units, reused, compiled, linked in TIMINGS.findall(stderr):
            if kind == "llvm":
                sample["clang units"] = float(compiled) * 1e3
                sample["clang whole program"] = float(linked) * 1e3
                assert reused == "0", "the program's units came from the cache"
            else:
                sample["runtime from cache"] = float(compiled) * 1e3
                sample["final link"] = float(linked) * 1e3
        emitted = folder / "units"
        started = time.monotonic()
        run([compiler, "emit-native", image, "--units", "-o", emitted], env)
        sample["write LLVM IR"] = (time.monotonic() - started) * 1e3
        sample["other"] = elapsed - sum(value for name, value in sample.items() if name != "wall")
        ir = sum(path.stat().st_size for path in emitted.rglob("*") if path.is_file())
        shutil.rmtree(emitted)
        if index:
            samples.append(sample)
    return {"stages": median(samples), "llvm_ir_bytes": ir, "runs": runs}


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--compiler", type=Path, default=ROOT / "build/ziran-compile")
    parser.add_argument("--program", action="append", choices=PROGRAMS)
    parser.add_argument("--target", action="append", choices=["zx", "native"])
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("-o", "--output", type=Path)
    options = parser.parse_args()
    env = {key: value for key, value in os.environ.items() if key not in ("CC", "FTLC")}
    env["ZIRAN_ROOT"] = str(ROOT)
    result = {}
    with tempfile.TemporaryDirectory(prefix="gpu-stages-") as temporary:
        folder = Path(temporary)
        env["XDG_CACHE_HOME"] = str(folder / "cache")
        for name in options.program or PROGRAMS:
            image, arguments = folder / f"{name}.zx", PROGRAMS[name]()
            targets = options.target or ["zx", "native"]
            zx = measure_zx(options.compiler.absolute(), arguments, image, env, options.runs if "zx" in targets else 1)
            result[name] = {"zx": zx} if "zx" in targets else {}
            if "native" in targets:
                result[name]["native"] = measure_native(options.compiler.absolute(), image, folder, folder / "cache", env, options.runs)
            for target, value in result[name].items():
                wall = value["stages"]["wall"]
                print(f"\n{name}, {target}: {wall:.1f} ms")
                for stage, spent in sorted(value["stages"].items(), key=lambda item: -item[1]):
                    if stage != "wall" and spent >= wall / 500:
                        print(f"  {stage:24} {spent:10.1f} ms {spent / wall * 100:5.1f} %")
    if options.output:
        options.output.write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()
