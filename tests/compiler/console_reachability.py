#!/usr/bin/env python3
"""Check console dependency selection against Node's observable output."""

import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
CASES = {
    "literal": (False, 'console.log("value %j");'),
    "concat": (False, 'let n=40; console.log("value: " + (n+2));'),
    "concat-right": (False, 'console.info(42 + " is the value");'),
    "conditional": (False, 'let n=42; console.debug(n ? "yes " + n : "no");'),
    "effect": (False, 'let n=0; function next(){n++;return n;} console.log("next " + next());'),
    "format": (True, 'console.log("value %j", {answer:42});'),
    "object": (True, 'console.log({answer:42});'),
    "mixed": (True, 'let n=42; console.log(n ? {answer:n} : "no");'),
    "detached": (True, 'const log=console.log; log("value " + 42);'),
    "computed": (True, 'let key="log"; console[key]("value " + 42);'),
    "replace": (True, 'console.log=function(s){console.info("changed " + s);}; console.log("value " + 42);'),
    "coercion-write": (True, 'const value={toString(){console.log=function(s){console.info("new " + s);};return "42";}}; console.log("value " + value); console.log("after");'),
    "shadow": (False, 'function write(console){console.log("value " + 42);} write({log(s){return s;}});'),
}


def run(*args, env):
    result = subprocess.run([str(x) for x in args], cwd=ROOT, env=env,
                            capture_output=True, timeout=90)
    assert result.returncode == 0, (args, result.stderr[-4000:])
    return result


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        for name, (adapter, source) in CASES.items():
            entry = work / (name + ".mjs")
            entry.write_text(source + "\n")
            image = ROOT / "build" / ("console-reachability-" + name + ".zx")
            run(ROOT / "build/ziran-compile", "build", entry, "-o", image, env=env)
            run(ROOT / "spec/zx-spec/build/zx01-check", image, env=env)
            graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image,
                                   "--graph", env=env).stdout)["graph"]
            modules = [module["identity"] for module in graph["modules"]]
            assert any("javascript/console.c" in str(x) for x in modules) == adapter, (name, modules)
            if not adapter:
                assert not any("javascript/json.c" in str(x) for x in modules), (name, modules)
            expected = run("node", entry, env=env)
            actual = run(ROOT / "build/ziran-run", image, env=env)
            assert (actual.stdout, actual.stderr) == (expected.stdout, expected.stderr), (
                name, actual.stdout, actual.stderr, expected.stdout, expected.stderr)
            print(f"PASS {name}: {image.stat().st_size} bytes; Node output and dependency graph", flush=True)


if __name__ == "__main__":
    main()
