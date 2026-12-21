#!/usr/bin/env python3
"""Check neutral handled calls on core, full and the C Wasm executor."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = "PASS handled calls: values, pre-unwind frames, nesting and GC\n"


def run(*command, env):
    result = subprocess.run(list(map(str, command)), cwd=ROOT, env=env,
                            text=True, capture_output=True, timeout=300)
    if result.returncode:
        # A bundled web check quotes its embedded reader; keep the message readable.
        lines = (result.stdout + result.stderr).splitlines()
        raise RuntimeError("\n".join(line[:300] for line in lines[-40:]))
    return result.stdout


def main():
    build = Path(os.environ.get("BUILD_DIR", ROOT / "build"))
    compiler, runner, core = (build / name for name in
                              ("ziran-compile", "ziran-run", "zx-core"))
    for tool in (compiler, runner, core, ROOT / "build/zx-reader.wasm"):
        if not tool.is_file():
            raise SystemExit(f"HandledCallGateUnavailable: missing {tool}")
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), TMPDIR=str(work),
                   ZIRAN_TEST_JOBS="1", ZIRAN_BUILD_JOBS="1")
        image = work / "handled-call.zx"
        run(compiler, "build", ROOT / "tests/zx-image/handled-call.c", "-o", image,
            env=env)
        for name, command in (("core", [core, image]),
                              ("full", [runner, image])):
            actual = run(*command, env=env)
            if actual != EXPECTED:
                raise AssertionError((name, EXPECTED, actual))
            print(f"PASS {name}: neutral handled calls")
        reject = work / "reject.mjs"
        run(ROOT / "node_modules/.bin/esbuild", "--bundle", "--platform=node",
            "--format=esm", "--target=node22", "--loader:.wasm=binary",
            ROOT / "tests/zx-image/handled-call-web.ts", "--outfile=" + str(reject), env=env)
        print(run("node", reject, image, env=env).strip())
        # A real mounted view uses the existing production C executor route.
        # The same C99 fixture runs on initialization before the view appears.
        view = work / "handled-view.zx"
        run(compiler, "build", ROOT / "tests/zx-image/handled-call-view.c", "-o", view,
            env=env)
        web = work / "handled"
        web.mkdir()
        run(compiler, "build", view, "--target", "web", "-o", web / "client", env=env)
        if not (web / "client.wasm").is_file():
            raise AssertionError("mounted view must use the shared C Wasm executor")
        (work / "handled.txt").write_text(EXPECTED)
        print(run("node", ROOT / "tests/zx-image/web_browser.mjs", work, "handled",
                  env=env).strip())


if __name__ == "__main__":
    main()
