#!/usr/bin/env python3
"""Array patterns and spread take values from every iterable, as in Node.

Each program runs as TypeScript and as JavaScript: interpreted, native and in
Chromium."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
SOURCES = ROOT / "tests/zx-image/destructuring"
STRIP = """const { stripTypeScriptTypes } = require("node:module");
const fs = require("node:fs");
const [, from, to] = process.argv;
fs.writeFileSync(to, stripTypeScriptTypes(fs.readFileSync(from, "utf8"), { mode: "transform" }));
"""


def run(*command):
    result = subprocess.run([str(part) for part in command], cwd=ROOT, text=True, capture_output=True,
                            timeout=300, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    if result.returncode:
        raise AssertionError(f"{command[0]}: {(result.stdout + result.stderr)[-1500:]}")
    return result.stdout


def compare(name, expected, text):
    if text != expected:
        lines = [f"{a!r} instead of {b!r}" for a, b in zip(text.splitlines(), expected.splitlines()) if a != b]
        raise AssertionError(f"{name}: {lines[:5] or text[-300:]}")


def check(work, source, kind, expected):
    name = f"{source.stem}{kind}"
    if kind == "js":
        source = work / f"{source.stem}.js"
    compiler = ROOT / "build/ziran-compile"
    image, program = work / f"{name}.zx", work / f"{name}.bin"
    run(compiler, "build", source, "-o", image)
    compare(f"{name}, interpreted", expected, run(ROOT / "build/ziran-run", image))
    run(compiler, "build", source, "--target", "native", "-o", program)
    compare(f"{name}, native", expected, run(program))
    run(compiler, "build", source, "--target", "web", "-o", work / name / "client")
    (work / f"{name}.txt").write_text(expected)
    run("node", ROOT / "tests/zx-image/web_browser.mjs", work, name)
    return f"PASS destructuring {name}: {len(expected.splitlines())} lines as in Node"


def main():
    with tempfile.TemporaryDirectory(prefix="destructuring-") as folder:
        work = Path(folder).resolve()
        jobs = []
        for source in sorted(SOURCES.glob("*.ts")):
            script = work / f"{source.stem}.js"
            run("node", "--no-warnings", "-e", STRIP, source, script)
            module = work / f"{source.stem}.mjs"
            module.write_text(script.read_text())
            expected = run("node", module)
            jobs += [(work, source, kind, expected) for kind in ("ts", "js")]
        with ThreadPoolExecutor(3) as pool:
            for line in pool.map(lambda job: check(*job), jobs):
                print(line)


if __name__ == "__main__":
    main()
