#!/usr/bin/env python3
"""Run the program files of the repository in a browser and compare them with native
output.

    python3 tests/zx-image/web_files.py [-n EVERY] [-o REPORT [--resume]] [PATH...]

With -o, each completion replaces REPORT atomically. During discovery false means
skipped, null means matched and a string describes a difference. The final report
omits skipped files. Use --resume only with unchanged sources, tools and options.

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
from concurrent.futures import Future, ThreadPoolExecutor, as_completed
from contextlib import closing
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
import threading

from web_budget import web_workers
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


def save(report, results):
    if report is None:
        return
    out = tempfile.NamedTemporaryFile(dir=report.parent, mode="w", delete=False)
    temporary = Path(out.name)
    try:
        with out:
            out.write(json.dumps(results, indent=1) + "\n")
        temporary.replace(report)
    finally:
        temporary.unlink(missing_ok=True)


def resume(report, files, chosen):
    results = json.loads(report.read_text())
    if not isinstance(results, dict) or results.keys() - set(files):
        raise SystemExit("report does not match selected files")
    for file, result in results.items():
        if result is False and file not in chosen:
            continue
        if result is not None and not (isinstance(result, str) and result):
            raise SystemExit(f"invalid report result for {file}")
    return results


def run_pending(work, browser, pending, chosen, report, results):
    workers, web_env = web_workers(len(pending), ENVIRONMENT)
    pool = ThreadPoolExecutor(workers)
    try:
        jobs = {}
        for number, source in pending:
            job = pool.submit(compare, work, browser, number, source, source in chosen, web_env)
            jobs[job] = source
        for job in as_completed(jobs):
            results[jobs[job]] = job.result()
            save(report, results)
    finally:
        pool.shutdown(cancel_futures=True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("-n", type=int, default=1)
    parser.add_argument("-o", type=Path)
    parser.add_argument("--resume", action="store_true",
                        help="reuse -o results only for unchanged inputs")
    parser.add_argument("path", nargs="*")
    options = parser.parse_args()
    if options.resume and not options.o:
        parser.error("--resume requires -o REPORT")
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
    results = resume(options.o, files, chosen) if options.resume else {}
    pending = [(i, file) for i, file in enumerate(files) if file not in results]
    if pending:
        save(options.o, results)
        with tempfile.TemporaryDirectory(prefix="web-files-") as folder:
            work = Path(folder).resolve()
            with closing(Browser(work)) as browser:
                run_pending(work, browser, pending, chosen, options.o, results)
    ran = {file: results[file] for file in files if results[file] is not False}
    save(options.o, ran)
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
