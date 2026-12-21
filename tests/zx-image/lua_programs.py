"""Building, running and timing the programs of the Lua differential tests.

Every program still gets a fresh image and a fresh native executable from the
production CLI, with the same commands and timeouts, and every run stays its
own process with its own environment, directory and checks. Independent
programs of one test build concurrently. The test's whole build budget is
min(4, usable CPUs); ZIRAN_TEST_JOBS can only lower it. Programs build
min(budget, programs) at a time
and each driver gets ZIRAN_BUILD_JOBS = budget // builders, so two builders
get 1 job each and a lone build gets the whole budget. A caller's own
ZIRAN_BUILD_JOBS can only lower that share, never raise the total above the
budget. Each driver call keeps its own build scratch.

When ZIRAN_TEST_TIMING names a file, every image build, native build and run
appends one JSON line with its phase, program and seconds.
"""

import json
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import threading
import time

_timing_lock = threading.Lock()


def _positive(name, text):
    if not text.isdigit() or int(text) < 1:
        raise SystemExit(f"{name} must be a positive integer, not {text!r}")
    return int(text)


def budget():
    usable = (len(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity")
              else os.cpu_count())
    limit = min(4, usable)
    text = os.environ.get("ZIRAN_TEST_JOBS")
    return limit if text is None else min(limit, _positive("ZIRAN_TEST_JOBS", text))


def timed(phase, name, function, *args, **kwargs):
    started = time.monotonic()
    try:
        return function(*args, **kwargs)
    finally:
        path = os.environ.get("ZIRAN_TEST_TIMING")
        if path:
            record = {"phase": phase, "program": name,
                      "seconds": round(time.monotonic() - started, 3)}
            with _timing_lock, open(path, "a") as handle:
                handle.write(json.dumps(record) + "\n")


class Program:
    """One entry with its image and native executable in FOLDER."""

    def __init__(self, name, entry, folder):
        self.name = name
        self.entry = Path(entry)
        self.image = Path(folder) / f"{name}.zx"
        self.native = Path(folder) / name


def _build(compiler, env, program, quiet):
    output = {"stdout": subprocess.DEVNULL} if quiet else {}
    timed("image", program.name, subprocess.run,
          [compiler, "build", program.entry, "-o", program.image],
          env=env, check=True, timeout=120, **output)
    timed("native", program.name, subprocess.run,
          [compiler, "build", program.image, "--target", "native", "-o", program.native],
          env=env, check=True, timeout=300, **output)


def build_all(compiler, env, programs, quiet=True):
    """Build every program, independent programs at once within the budget.
    After the started builds finish, the first failure in program order is
    raised."""
    total = budget()
    workers = min(total, len(programs))
    share = total // workers
    if "ZIRAN_BUILD_JOBS" in env:
        share = min(share, _positive("ZIRAN_BUILD_JOBS", env["ZIRAN_BUILD_JOBS"]))
    env = dict(env, ZIRAN_BUILD_JOBS=str(share))
    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = [pool.submit(_build, compiler, env, program, quiet)
                   for program in programs]
        for future in futures:
            future.result()


def check_output(program, command, **kwargs):
    return timed("run", program.name, subprocess.check_output, command, **kwargs)


def run(program, command, **kwargs):
    return timed("run", program.name, subprocess.run, command, **kwargs)


def outputs(program, runner, env):
    """The text each backend prints: interpreter, then native AOT."""
    return {label: check_output(program, command, text=True, env=env, timeout=60)
            for label, command in (("interpreter", [runner, program.image]),
                                   ("native", [program.native]))}
