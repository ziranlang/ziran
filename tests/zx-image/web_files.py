#!/usr/bin/env python3
"""Run the program files of the repository in a browser and compare them with native
output.

    python3 tests/zx-image/web_files.py [-n EVERY] [-o REPORT] [PATH...]

By default two files run at once. ZIRAN_TEST_JOBS selects the number of files
up to four or the available CPUs, whichever is smaller. Web builds split that
CPU budget between files. Lower EMCC_CORES and BINARYEN_CORES limits are kept.

PATH selects files by the start of their name; without one, FOLDERS. -n 10 takes every
tenth file. A file named exactly must qualify or the command fails. A file takes part if it prints something natively, always the same, and ends
without an error. Its web build, whose engine is cut to what the program needs, must
print the same in Chromium. web_files.txt lists the files that do not, each with the
reason; a file that is new there or no longer belongs there fails the run.
"""
import argparse
from concurrent.futures import Future, ThreadPoolExecutor
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading

from web_programs import ENVIRONMENT, ROOT, tool

FRONTENDS = tuple(sorted((ROOT / "src/compiler/frontends").glob("*/tests/sdk")))
FOLDERS = (*(str(folder.relative_to(ROOT)) + "/" for folder in FRONTENDS),
           "tests/compiler/", "tests/zx-image/", "tests/coverage/python/programs/")
LANGUAGES = (".ts", ".tsx", ".js", ".mjs", ".lua", ".py", ".java", ".c")
KNOWN = Path(__file__).with_suffix(".txt")


class Browser:
    """One Chromium for all pages below FOLDER."""

    def __init__(self, folder):
        self.waiting, self.lock = {}, threading.Lock()
        self.process = subprocess.Popen(["node", Path(__file__).with_suffix(".mjs"), folder],
                                        cwd=ROOT, text=True, stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE)
        threading.Thread(target=self.read, daemon=True).start()

    def read(self):
        for line in self.process.stdout:
            answer = json.loads(line)
            self.waiting.pop(answer["folder"]).set_result(answer.get("wrong"))
        with self.lock:
            for future in self.waiting.values():
                future.set_exception(RuntimeError("the browser has ended"))

    def check(self, folder, expected):
        future = Future()
        with self.lock:
            self.waiting[folder] = future
            self.process.stdin.write(json.dumps({"folder": folder, "expected": expected}) + "\n")
            self.process.stdin.flush()
        return future.result()

    def close(self):
        self.process.stdin.close()
        self.process.wait()


def web_workers(files, cpus, environment):
    """Budget parallelism across files and within each web tool invocation."""
    def limit(name, default):
        value = environment.get(name, str(default))
        if not value.isdecimal() or int(value) < 1:
            raise SystemExit(f"{name} must be a positive integer")
        return int(value)

    budget = min(4, cpus)
    workers = min(max(1, files), budget, limit("ZIRAN_TEST_JOBS", 2))
    share = budget // workers
    web = environment.copy()
    for name in ("EMCC_CORES", "BINARYEN_CORES"):
        web[name] = str(min(share, limit(name, share)))
    return workers, web


def execute(*command, seconds=60, env=ENVIRONMENT):
    return subprocess.run([str(part) for part in command], cwd=ROOT, env=env,
                          capture_output=True, stdin=subprocess.DEVNULL, timeout=seconds)


def steady(source, image):
    """Return stable native output or explain why this file cannot be compared."""
    built = execute(tool("ziran-compile"), "build", source, "-o", image)
    if built.returncode or not image.is_file():
        return None, f"native build failed: {built.stderr.decode(errors='replace')[-600:]}"
    outputs = []
    for attempt in (1, 2):
        result = execute(tool("ziran-run"), image)
        if result.returncode or result.stderr:
            detail = result.stderr.decode(errors="replace")[-600:]
            return None, f"native run {attempt} exited {result.returncode}: {detail}"
        if not result.stdout.strip():
            return None, f"native run {attempt} printed nothing"
        outputs.append(result.stdout)
    if outputs[0] != outputs[1]:
        return None, "native runs printed different output"
    return outputs[0].decode(errors="replace").rstrip(), None


def compare(work, browser, number, source, explicit, web_env):
    """What is wrong with the page of this file, None for nothing, or False if it does
    not take part."""
    folder = work / str(number)
    folder.mkdir()
    try:
        try:
            expected, problem = steady(source, folder / "image.zx")
        except subprocess.TimeoutExpired as error:
            problem = f"{Path(error.cmd[0]).name} timed out after {error.timeout} seconds"
        if problem:
            # Discovery also visits interactive programs. A named file must run.
            if explicit:
                raise SystemExit(f"FAIL {source}: {problem}")
            return False
        try:
            built = execute(tool("ziran-compile"), "build", source, "--target", "web", "-o",
                            folder / "index", seconds=600, env=web_env)
        except subprocess.TimeoutExpired as error:
            return f"web build timed out after {error.timeout} seconds"
        if built.returncode:
            return f"web build failed: {built.stderr.decode()[-600:]}"
        return browser.check(str(number), expected)
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("-n", type=int, default=1)
    parser.add_argument("-o", type=Path)
    parser.add_argument("path", nargs="*")
    options = parser.parse_args()
    chosen = tuple(options.path) or FOLDERS
    # Files named here may be new. The usual run takes only what Git has.
    new = ["--cached", "--others", "--exclude-standard"] if options.path else []
    listed = subprocess.run(["git", "ls-files", *new], cwd=ROOT, capture_output=True, text=True,
                            check=True).stdout.splitlines()
    for folder in FRONTENDS:
        nested = subprocess.check_output(["git", "ls-files", *new, "--", "."], cwd=folder, text=True)
        listed.extend(str(folder.relative_to(ROOT) / path) for path in nested.splitlines())
    files = [file for file in listed if file.startswith(chosen) and file.endswith(LANGUAGES)]
    files = files[::options.n]
    known = dict(line.split("\t", 1) for line in KNOWN.read_text().splitlines()
                 if line and not line.startswith("#"))
    cpus = len(os.sched_getaffinity(0)) if hasattr(os, "sched_getaffinity") else os.cpu_count()
    workers, web_env = web_workers(len(files), cpus, ENVIRONMENT)
    with tempfile.TemporaryDirectory(prefix="web-files-") as folder:
        work = Path(folder).resolve()
        browser = Browser(work)
        try:
            with ThreadPoolExecutor(workers) as pool:
                def check(item):
                    number, source = item
                    return compare(work, browser, number, source, source in chosen, web_env)

                results = dict(zip(files, pool.map(check, enumerate(files))))
        finally:
            browser.close()
    ran = {file: text for file, text in results.items() if text is not False}
    if options.o:
        options.o.write_text(json.dumps(ran, indent=1) + "\n")
    failed = [file for file, text in ran.items() if text and file not in known]
    passed = [file for file, text in ran.items() if not text and file in known]
    for file in failed:
        print(f"FAIL {file}: {ran[file]}")
    for file in passed:
        print(f"PASSES NOW {file}: take it out of {KNOWN.name}")
    if failed or passed or not ran:
        raise SystemExit(f"FAIL: {len(failed)} of {len(ran)} files, {len(passed)} listed ones pass")
    print(f"PASS {len(ran)} program files, of which {len(known.keys() & ran.keys())} are known "
          f"to differ; {len(files) - len(ran)} others are no such programs")


if __name__ == "__main__":
    main()
