#!/usr/bin/env python3
"""Ziran builds its own compiler with `ziran cc`, and that compiler builds itself again.

    python3 tests/compiler/self_build.py            # three generations, images, tools
    python3 tests/compiler/self_build.py --gpu --skip-images  # GPU and CPU host tools

The second and third generation must be the same bytes. The builds run with an empty
PATH, so that no other compiler, assembler or linker can help. ZIRAN_COMPILER names the
first compiler; the default is build/ziran-compile. For speed against other compilers see
tests/benchmarks/c-compilers.
"""

import argparse
import os
from pathlib import Path
import resource
import subprocess
import sys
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
    gpu = "--gpu" in command
    done = subprocess.run([*command, *options, *sources, *libraries, "-o", output], cwd=ROOT,
                          env=dict(os.environ, ZIRAN_ROOT=str(ROOT), PATH=path),
                          stderr=subprocess.PIPE if gpu else None, text=True)
    if gpu:
        print(done.stderr, end="", file=sys.stderr)
    done.check_returncode()
    if gpu:
        for stage in ("code: sizes", "code: write"):
            assert f"gpu: {stage} " in done.stderr, f"{output.name}: missing GPU stage {stage}"
    clock = time.perf_counter() - start
    after = resource.getrusage(resource.RUSAGE_CHILDREN)
    return clock, after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime


def own(compiler, jobs, gpu=False):
    return [str(compiler), "cc", "-j", str(jobs)] + (["--gpu"] if gpu else [])


def generations(first, sources, jobs, folder, gpu=False):
    builders = [first]
    for number in (1, 2, 3):
        output = folder / f"compile-{number}"
        clock, processor = build(own(builders[-1], jobs, gpu), COMPILER_FLAGS, sources, output, ["-lm"])
        print(f"generation {number}: {processor:.1f} s of processor time, {clock:.1f} s on the clock",
              flush=True)
        builders.append(output)
    second, third = (path.read_bytes() for path in builders[2:])
    assert second == third, "the second and the third generation differ"
    single = folder / "compile-one-thread"
    build(own(builders[3], 1), COMPILER_FLAGS, sources, single, ["-lm"])
    assert single.read_bytes() == third, "single-threaded CPU build differs from generation 3"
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


def small_tools(compiler, jobs, folder, gpu=False):
    """ziran-cache and ziran-android-crypto behave as those of the system's C compiler."""
    # Without arguments ziran-cache cleans the user's cache, so give it an empty one.
    home = folder / "home"
    home.mkdir()
    settings = dict(os.environ, HOME=str(home), XDG_CACHE_HOME=str(home))
    for name, sources in (("cache", CACHE), ("android", ANDROID)):
        tools = []
        for command, path in ((own(compiler, jobs, gpu), ""), (["cc"], os.environ["PATH"])):
            tools.append(folder / f"{name}-{len(tools)}")
            build(command, ["-std=c99", *FLAGS], sources, tools[-1], path=path)
        for arguments in ([], ["--help"], ["true"], ["no-such-file"]):
            done = [subprocess.run([tool, *arguments], executable=tool, cwd=folder, capture_output=True,
                                   stdin=subprocess.DEVNULL, env=settings) for tool in tools]
            answers = [(run.returncode, run.stdout, run.stderr.replace(tool.name.encode(), b"TOOL"))
                       for tool, run in zip(tools, done)]
            assert answers[0] == answers[1], f"{name} {arguments}: {answers}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--gpu", action="store_true",
                        help="build all generations and both tools on the GPU, compare with CPU")
    parser.add_argument("--skip-images", action="store_true", help="check only the host tools")
    options = parser.parse_args()
    if options.gpu:
        subprocess.run([sys.executable, ROOT / "src/compiler/tools/gpu-shaders.py", "--check",
                        "machine_items", "machine_shrink"], check=True)
    current = Path(os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile")).resolve()
    sources = compiler_sources()
    with tempfile.TemporaryDirectory(prefix="ziran-self-") as scratch:
        folder = Path(scratch)
        compiler = generations(current, sources, options.jobs, folder, options.gpu)
        if not options.skip_images:
            same_images(current, compiler, folder)
        small_tools(compiler, options.jobs, folder, options.gpu)
    mode = "GPU" if options.gpu else "CPU"
    images = "" if options.skip_images else f", {len(PROGRAMS)} images match"
    print(f"PASS {len(sources)} C files: {mode} generations 2 and 3 match the single-threaded CPU "
          f"build byte for byte, both tools match system cc behavior{images}")


if __name__ == "__main__":
    main()
