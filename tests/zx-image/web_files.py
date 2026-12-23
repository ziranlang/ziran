#!/usr/bin/env python3
"""Run the program files of the repository in a browser and compare them with native
output.

    python3 tests/zx-image/web_files.py [-n EVERY] [-o REPORT] [PATH...]

PATH selects files by the start of their name; without one, FOLDERS. -n 10 takes every
tenth file. A file takes part if it prints something natively, always the same, and ends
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

FOLDERS = ("tests/compiler/", "tests/zx-image/", "tests/coverage/python/programs/")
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


def execute(*command, seconds=20):
    try:
        return subprocess.run([str(part) for part in command], cwd=ROOT, env=ENVIRONMENT,
                              capture_output=True, stdin=subprocess.DEVNULL, timeout=seconds)
    except subprocess.TimeoutExpired:
        return None


def steady(source, image):
    """What this program prints, or None if it is none that prints the same twice and
    ends well."""
    built = execute(tool("ziran-compile"), "build", source, "-o", image)
    if not built or built.returncode or not image.is_file():
        return None
    first, second = (execute(tool("ziran-run"), image) for _ in range(2))
    if (not first or not second or first.returncode or first.stderr
            or first.stdout != second.stdout):
        return None
    return first.stdout.decode(errors="replace").rstrip()


def compare(work, browser, number, source):
    """What is wrong with the page of this file, None for nothing, or False if it does
    not take part."""
    folder = work / str(number)
    folder.mkdir()
    try:
        expected = steady(source, folder / "image.zx")
        if not expected:
            return False
        built = execute(tool("ziran-compile"), "build", source, "--target", "web", "-o",
                        folder / "index", seconds=600)
        if not built or built.returncode:
            return f"web build failed: {built.stderr.decode()[-600:] if built else 'too slow'}"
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
    files = [file for file in listed if file.startswith(chosen) and file.endswith(LANGUAGES)]
    files = files[::options.n]
    known = dict(line.split("\t", 1) for line in KNOWN.read_text().splitlines()
                 if line and not line.startswith("#"))
    with tempfile.TemporaryDirectory(prefix="web-files-") as folder:
        work = Path(folder).resolve()
        browser = Browser(work)
        try:
            with ThreadPoolExecutor(int(os.environ.get("ZIRAN_TEST_JOBS", "4"))) as pool:
                results = dict(zip(files, pool.map(lambda item: compare(work, browser, *item),
                                                   enumerate(files))))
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
