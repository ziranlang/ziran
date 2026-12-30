#!/usr/bin/env python3
"""Compare Ziran's C compiler with FTLC, Clang, GCC and TCC, always all five, at -O2.

    python3 tests/benchmarks/c-compilers/compare.py [--rounds 5] [-o results.json]

It measures how long each one takes to build ziran-compile, how fast that ziran-compile then
builds three examples, and how fast the programs in programs.c run. The compilers take turns.
Results must agree: the same images from every ziran-compile, the same checksums.
"""

import argparse
from concurrent.futures import ThreadPoolExecutor
import datetime
import json
import math
import os
from pathlib import Path
import platform
import resource
import statistics
import subprocess
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "tests/compiler"))
from self_build import COMPILER_FLAGS, compiler_sources  # noqa: E402

COMPILERS = ["Ziran", "FTLC", "Clang", "GCC", "TCC"]
EXAMPLES = {"python-libs": "examples/python-libs/main.py", "react": "examples/react/main.tsx",
            "gdx": "examples/gdx/Catch.java"}
PROGRAMS = ["nbody", "mandelbrot", "matrix", "sieve", "sort", "words", "bits", "machine"]
JOBS = 4


def timed(work):
    """What WORK returns, its time on the clock and the processor time of its processes."""
    before, start = resource.getrusage(resource.RUSAGE_CHILDREN), time.perf_counter()
    result = work()
    clock, after = time.perf_counter() - start, resource.getrusage(resource.RUSAGE_CHILDREN)
    return result, clock, after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime


def run(command, **settings):
    done = subprocess.run([str(part) for part in command], cwd=ROOT, capture_output=True,
                          env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), **settings)
    if done.returncode:
        raise SystemExit(f"{command[0]} failed: {done.stderr.decode(errors='replace')[:2000]}")
    return done.stdout


def compilers():
    ziran = Path(os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile")).resolve()
    whole = {"Ziran": [ziran, "cc", "-j", JOBS],
             "FTLC": ["ftlc", "-j", JOBS, "-march=x86-64", "-w", "-include", HERE / "ftlc.h"]}
    single = {"Clang": ["clang", "-w"], "GCC": ["gcc", "-w"], "TCC": ["sh", "tools/tcc.sh"]}
    return whole, single


def versions():
    tcc = run(["sh", "tools/tcc.sh", "-print-prog-name=cc"]).decode().strip()
    commit = subprocess.check_output(["git", "-C", "src/compiler", "rev-parse", "--short", "HEAD"],
                                     cwd=ROOT, text=True).strip()
    first = {name: run([command, option]).decode().splitlines()[0] for name, command, option in (
        ("FTLC", "ftlc", "--version"), ("Clang", "clang", "--version"),
        ("GCC", "gcc", "--version"), ("TCC", tcc, "-v"))}
    return {"Ziran": f"ziran-compiler {commit}", **first}


def build(name, options, sources, output):
    """Ziran and FTLC take all files at once with JOBS threads, the others as many processes."""
    whole, single = compilers()
    if name in whole:
        run([*whole[name], *options, *sources, "-lm", "-o", output])
        return
    folder = Path(f"{output}.objects")
    folder.mkdir(exist_ok=True)
    objects = [folder / f"{index}.o" for index in range(len(sources))]
    with ThreadPoolExecutor(JOBS) as pool:
        list(pool.map(lambda pair: run([*single[name], *options, "-c", pair[0], "-o", pair[1]]),
                      zip(sources, objects)))
    run([*single[name], *objects, "-lm", "-o", output])


def measure(rounds, folder):
    sources = compiler_sources()
    # Programs of FTLC cannot load the Vulkan library, so every build leaves the GPU out.
    options = [*COMPILER_FLAGS, "-DZIRAN_NO_GPU"]
    tools = {name: folder / f"compile-{name}" for name in COMPILERS}
    programs = {name: folder / f"programs-{name}" for name in COMPILERS}
    samples = {}

    def add(group, task, name, clock, processor):
        samples.setdefault((group, task), {}).setdefault(name, []).append((clock, processor))

    for name in COMPILERS:
        build(name, ["-O2"], [HERE / "programs.c"], programs[name])
    for turn in range(rounds):
        order = COMPILERS[turn % 5:] + COMPILERS[:turn % 5]
        if turn < min(rounds, 3):
            for name in order:
                _, *times = timed(lambda: build(name, options, sources, tools[name]))
                add("build", "ziran-compile", name, *times)
        for task, source in EXAMPLES.items():
            images = {}
            for name in order:
                image = folder / "example.zx"
                _, *times = timed(lambda: run([tools[name], "build", source, "-o", image]))
                images[name] = image.read_bytes()
                add("compiler", task, name, *times)
            assert len(set(images.values())) == 1, f"{task}: the images differ"
        for task in PROGRAMS:
            answers = {}
            for name in order:
                answers[name], *times = timed(lambda: run([programs[name], task]))
                add("programs", task, name, *times)
            assert len(set(answers.values())) == 1, f"{task}: {answers}"
        print(f"round {turn + 1} of {rounds}", file=sys.stderr, flush=True)
    return samples


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rounds", type=int, default=5)
    parser.add_argument("-o", "--output", type=Path)
    options = parser.parse_args()
    load = os.getloadavg()[0]
    with tempfile.TemporaryDirectory(prefix="c-compilers-") as folder:
        samples = measure(options.rounds, Path(folder))
    result = {"date": datetime.date.today().isoformat(), "machine": platform.node(),
              "load": [round(load, 1), round(os.getloadavg()[0], 1)], "rounds": options.rounds,
              "versions": versions(), "seconds": {}}
    print(f"{'median seconds':<26}" + "".join(f"{name:>9}" for name in COMPILERS))
    ratios = {}
    for (group, task), row in samples.items():
        clock, processor = ({name: statistics.median(pair[column] for pair in row[name])
                             for name in COMPILERS} for column in (0, 1))
        result["seconds"].setdefault(group, {})[task] = {
            "clock": {name: round(value, 4) for name, value in clock.items()},
            "processor": {name: round(value, 4) for name, value in processor.items()}}
        if group == "build":
            print(f"{'build, clock':<26}" + "".join(f"{clock[name]:9.3f}" for name in COMPILERS))
        label = "build, processor" if group == "build" else f"{group}: {task}"
        print(f"{label:<26}" + "".join(f"{processor[name]:9.3f}" for name in COMPILERS))
        for name in COMPILERS:
            ratios.setdefault(group, {}).setdefault(name, []).append(processor[name] / processor["GCC"])
    result["against_gcc"] = {
        group: {name: round(math.exp(statistics.fmean(map(math.log, values))), 3)
                for name, values in row.items()} for group, row in ratios.items() if group != "build"}
    for group, row in result["against_gcc"].items():
        print(f"{group + ', GCC = 1':<26}" + "".join(f"{row[name]:9.2f}" for name in COMPILERS))
    if options.output:
        options.output.write_text(json.dumps(result, indent=2) + "\n")


if __name__ == "__main__":
    main()
