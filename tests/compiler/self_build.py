#!/usr/bin/env python3
"""Ziran builds its own compiler with `ziran cc`, and that compiler builds itself again.

    python3 tests/compiler/self_build.py            # three generations, images, tools
    python3 tests/compiler/self_build.py --time 5   # and times against FTLC and GCC, in turns

The second and third generation must be the same bytes. The builds run with an empty
PATH, so that no other compiler, assembler or linker can help. ZIRAN_COMPILER names the
first compiler; the default is build/ziran-compile.
"""

import argparse
import os
from pathlib import Path
import resource
import statistics
import subprocess
import tempfile
import time

from host_compilers import PROGRAMS, ROOT

FLAGS = ["-O2", "-Wall", "-Wextra"]
COMPILER_FLAGS = ["-std=gnu11", *FLAGS, "-DZIRAN_NATIVE", "-Isrc",
                  '-DZIRAN_COMPILER_INPUTS=""', '-DZIRAN_RUNNER_INPUTS=""']
CACHE = ["src/compiler/tools/cache-retain.c"]
ANDROID = [f"src/compiler/tools/android_crypto/{name}.c" for name in ("main", "profile")]


def compiler_sources():
    """What the Makefile compiles, as it names them."""
    rule = "sources-of-compiler: ; @printf '%s\\n' $(sort $(COMPILER_SRCS) $(ZX_CORE))"
    return subprocess.check_output(
        ["make", "-s", "--no-print-directory", "SELF=0", "TCC=0", "--eval=" + rule,
         "sources-of-compiler"], cwd=ROOT, text=True).split()


def build(command, options, sources, output, libraries=(), path=""):
    before = resource.getrusage(resource.RUSAGE_CHILDREN)
    start = time.perf_counter()
    subprocess.run([*command, *options, *sources, *libraries, "-o", output], cwd=ROOT, check=True,
                   env=dict(os.environ, ZIRAN_ROOT=str(ROOT), PATH=path))
    clock = time.perf_counter() - start
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    return clock, after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime


def own(compiler, jobs):
    return [str(compiler), "cc", "-j", str(jobs)]


def generations(first, sources, jobs, folder):
    builders = [first]
    for number in (1, 2, 3):
        output = folder / f"compile-{number}"
        clock, processor = build(own(builders[-1], jobs), COMPILER_FLAGS, sources, output, ["-lm"])
        print(f"generation {number}: {processor:.1f} s of processor time, {clock:.1f} s on the clock",
              flush=True)
        builders.append(output)
    second, third = (path.read_bytes() for path in builders[2:])
    assert second == third, "the second and the third generation differ"
    single = folder / "compile-one-thread"
    build(own(builders[3], 1), COMPILER_FLAGS, sources, single, ["-lm"])
    assert single.read_bytes() == third, "one thread writes another program than several"
    return builders[3]


def same_images(current, compiler, folder):
    for program in PROGRAMS:
        images = []
        for builder in (current, compiler):
            image = folder / "image.zx"
            subprocess.run([builder, "build", program, "-o", image], cwd=ROOT, check=True,
                           env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), stdout=subprocess.DEVNULL)
            images.append(image.read_bytes())
        assert images[0] == images[1], f"{program}: another image from the compiler that Ziran built"


def small_tools(compiler, jobs, folder):
    """ziran-cache and ziran-android-crypto behave as those of the system's C compiler."""
    # Without arguments ziran-cache cleans the user's cache, so give it an empty one.
    home = folder / "home"
    home.mkdir()
    settings = dict(os.environ, HOME=str(home), XDG_CACHE_HOME=str(home))
    for name, sources in (("cache", CACHE), ("android", ANDROID)):
        tools = []
        for command, path in ((own(compiler, jobs), ""), (["cc"], os.environ["PATH"])):
            tools.append(folder / f"{name}-{len(tools)}")
            build(command, ["-std=c99", *FLAGS], sources, tools[-1], path=path)
        for arguments in ([], ["--help"], ["true"], ["no-such-file"]):
            done = [subprocess.run([tool, *arguments], executable=tool, cwd=folder, capture_output=True,
                                   stdin=subprocess.DEVNULL, env=settings) for tool in tools]
            answers = [(run.returncode, run.stdout, run.stderr.replace(tool.name.encode(), b"TOOL"))
                       for tool, run in zip(tools, done)]
            assert answers[0] == answers[1], f"{name} {arguments}: {answers}"


def compare_times(compiler, sources, jobs, rounds, folder):
    """How long the build takes with ziran cc, with the installed FTLC and with GCC, which
    gets one file after the other, and what the results take to work."""
    version = subprocess.run(["ftlc", "--version"], check=True, capture_output=True, text=True)
    print(version.stdout.strip())
    ftlc = ["ftlc", "-j", str(jobs), "-march=x86-64", "-w", "-include", "tests/compiler/ftlc.h"]
    builds = {"FTLC": (ftlc, os.environ["PATH"]), "GCC": (["gcc", "-w"], os.environ["PATH"]),
              "ziran cc": (own(compiler, jobs), "")}
    # A program that FTLC builds cannot load the Vulkan library, so all leave the GPU out.
    flags = [*COMPILER_FLAGS, "-DZIRAN_NO_GPU"]
    outputs = {name: folder / f"time-{index}" for index, name in enumerate(builds)}
    times = {(name, what): [] for name in builds for what in ("build", "compile")}
    for _ in range(rounds):
        for name, (command, path) in builds.items():
            times[name, "build"].append(build(command, flags, sources, outputs[name], ["-lm"], path))
        for name, output in outputs.items():
            before = resource.getrusage(resource.RUSAGE_CHILDREN)
            start = time.perf_counter()
            subprocess.run([output, "build", "examples/react/main.tsx", "-o", folder / "time.zx"],
                           cwd=ROOT, check=True, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                           stdout=subprocess.DEVNULL)
            after = resource.getrusage(resource.RUSAGE_CHILDREN)
            times[name, "compile"].append((time.perf_counter() - start, after.ru_utime + after.ru_stime
                                           - before.ru_utime - before.ru_stime))
    for (name, what), pairs in times.items():
        clock, processor = (statistics.median(column) for column in zip(*pairs))
        task = "builds ziran-compile" if what == "build" else "'s ziran-compile builds examples/react"
        print(f"{name}{'' if what == 'compile' else ' '}{task}: {processor:.2f} s of processor time, "
              f"{clock:.2f} s on the clock (median of {rounds})")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--time", type=int, default=0, metavar="ROUNDS")
    parser.add_argument("--jobs", type=int, default=4)
    options = parser.parse_args()
    current = Path(os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile")).resolve()
    sources = compiler_sources()
    with tempfile.TemporaryDirectory(prefix="ziran-self-") as scratch:
        folder = Path(scratch)
        compiler = generations(current, sources, options.jobs, folder)
        same_images(current, compiler, folder)
        small_tools(compiler, options.jobs, folder)
        if options.time:
            compare_times(compiler, sources, options.jobs, options.time, folder)
    print(f"PASS {len(sources)} C files: generations 2 and 3 are the same bytes, "
          f"{len(PROGRAMS)} images match")


if __name__ == "__main__":
    main()
