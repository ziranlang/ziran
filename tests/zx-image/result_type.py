#!/usr/bin/env python3
"""Check RESULT_TYPE on the interpreters, native code and the web runner."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = "PASS result types: closures and values without one\n"


def run(*command, env):
    result = subprocess.run(list(map(str, command)), cwd=ROOT, env=env,
                            text=True, capture_output=True, timeout=300)
    if result.returncode:
        lines = (result.stdout + result.stderr).splitlines()
        raise RuntimeError("\n".join(line[:300] for line in lines[-40:]))
    return result.stdout


def main():
    build = Path(os.environ.get("BUILD_DIR", ROOT / "build"))
    compiler, runner, core = (build / name for name in
                              ("ziran-compile", "ziran-run", "zx-core"))
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=str(work),
                   ZIRAN_TEST_JOBS="1", ZIRAN_BUILD_JOBS="1")
        source, image = ROOT / "tests/zx-image/result-type.c", work / "result-type.zx"
        run(compiler, "build", source, "-o", image, env=env)
        native = work / "result-type"
        run(compiler, "build", source, "--target", "native", "-o", native, env=env)
        for name, command in (("core", [core, image]), ("full", [runner, image]),
                              ("native", [native])):
            actual = run(*command, env=env)
            if actual != EXPECTED:
                raise AssertionError((name, EXPECTED, actual))
            print(f"PASS {name}: declared result types")
        web = work / "web.mjs"
        run(ROOT / "node_modules/.bin/esbuild", "--bundle", "--platform=node",
            "--format=esm", "--target=node22", "--loader:.wasm=binary",
            ROOT / "tests/zx-image/result-type-web.ts", "--outfile=" + str(web), env=env)
        print(run("node", web, image, env=env).strip())


if __name__ == "__main__":
    main()
