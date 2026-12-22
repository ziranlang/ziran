#!/usr/bin/env python3
"""Run the scripts of compiled HTML pages in a browser.

A page takes another route than a program: its scripts share one image that is
built into a static script file. Numeric operations need the image reader's C
core, so only pages that use one may carry the reader."""

import os
import shutil
import subprocess
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MATH = '''const list = [3, 1, 2].map((n) => n * 1.5);
console.log([Math.sqrt(2), Math.max(...list), Math.round(-2.5), 7 % 4, 2 ** 10,
  (0.1 + 0.2).toFixed(3), parseInt("ff", 16), Math.hypot(3, 4)].join(" "));'''
# A page's files, the lines its scripts print, and whether they calculate.
PAGES = {
    "module": ({"index.html": '<script type="module">console.log(43);</script>'}, ["43"], True),
    "classic": ({"index.html": '<script>console.log("a" + 1);</script>'}, ["a1"], True),
    "external": ({
        "index.html": '<script src="./one.js"></script>'
                      '<script type="module" src="./two.mjs"></script>',
        "one.js": 'var shared = 20; console.log("one", shared);',
        "two.mjs": 'import {half} from "./half.mjs"; console.log("two", half(shared));',
        "half.mjs": "export const half = (value) => value / 2;",
    }, ["one 20", "two 10"], True),
    "several": ({
        "index.html": '<script>var count = 1;</script><p id="out"></p>'
                      '<script>count += 1; console.log("second", count);</script>'
                      '<script type="module">count += 1; console.log("third", count);</script>'
                      '<script type="module">console.log("fourth", count);</script>',
    }, ["second 2", "third 3", "fourth 3"], True),
    "handler": ({
        "index.html": '<button id="b" onclick="press(Math.max(1, 2))">x</button>'
                      '<script>function press(n) { console.log(JSON.stringify([n])); }'
                      'document.getElementById("b").click();</script>',
    }, ["[2]"], True),
    "calculations": ({"index.html": f'<script type="module">{MATH}</script>'},
                     ["1.4142135623730951 4.5 -2 3 1024 0.300 255 5"], True),
    "quiet": ({
        "index.html": '<p id="out">before</p>'
                      '<script>document.getElementById("out").textContent = "after";</script>'
                      '<script type="module">document.title = document.title + "!";</script>',
    }, [], False),
}


def build(directory, name):
    source = directory / name
    source.mkdir()
    for file, text in PAGES[name][0].items():
        if file.endswith(".html"):
            text = f'<!doctype html><meta charset="utf-8"><title>page</title><body>{text}</body>\n'
        (source / file).write_text(text, encoding="utf-8")
    result = subprocess.run(
        [os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile"), "build",
         source / "index.html", "--target", "web", "-o", source / "web/index"],
        env={**os.environ, "ZIRAN_ROOT": str(ROOT)}, text=True, timeout=300,
        stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    assert result.returncode == 0, f"{name}: {result.stdout}"


def first_builds(directory):
    """Build two pages at once in a build folder that has no image reader yet.

    The second build starts when the first one's reader appears, so it stops on
    a reader that is not complete. Without Emscripten the build names it."""
    build_folder = directory / "first-build"
    build_folder.mkdir()
    page = directory / "module/index.html"
    command = [os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile"), "build", page,
               "--target", "web", "-o"]
    environment = {**os.environ, "ZIRAN_ROOT": str(ROOT), "BUILD_DIR": str(build_folder)}
    missing = subprocess.run([*command, directory / "without/index"], text=True, timeout=120,
                             env={**environment, "EMCC": "/missing/emcc"},
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    assert missing.returncode and "Emscripten" in missing.stdout, missing.stdout
    reader = build_folder / "zx-reader.wasm"
    assert not reader.exists(), "a failed build left an image reader"
    with ThreadPoolExecutor(2) as pool:
        def run(name):
            return subprocess.run([*command, directory / name / "index"], env=environment,
                                  text=True, timeout=300, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT)
        first = pool.submit(run, "first")
        while not reader.exists() and not first.done():
            time.sleep(0.002)
        second = pool.submit(run, "second")
        for result in (first.result(), second.result()):
            assert result.returncode == 0, result.stdout


def main():
    chromium = os.environ.get("CHROMIUM") or shutil.which("chromium")
    with tempfile.TemporaryDirectory() as scratch:
        directory = Path(scratch)
        with ThreadPoolExecutor(3) as pool:
            list(pool.map(lambda name: build(directory, name), PAGES))
        first_builds(directory)
        for name, (_, lines, calculates) in PAGES.items():
            web = directory / name / "web"
            expected = ["--text=#out=after", "--text=title=page!"] if name == "quiet" else lines
            subprocess.run(["node", ROOT / "tests/zx-image/web_page_scripts.mjs", web, *expected],
                           env={**os.environ, "CHROMIUM": chromium}, check=True, timeout=60)
            runtime = (web / "_zx/runtime.js").read_text(encoding="utf-8")
            assert ("AGFzbQ" in runtime) == calculates, f"{name}: reader in the page"
    print(f"PASS {len(PAGES)} HTML pages run their scripts in Chromium")


main()
