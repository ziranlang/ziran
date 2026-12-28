#!/usr/bin/env python3
"""Build every published library entry and link all images into one program.

The compiler compares each copy of a shared file instruction by instruction and
names two copies that differ. Different import orders load the copies differently.
Only Lua, Python's byte strings and tracebacks, and what is built on them may need the
Wasm C executor on a page, which has no DOM there.
"""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile

SDK = Path(__file__).resolve().parents[3]
COMPILER = SDK / "build/ziran-compile"
WASM_ONLY = ["love", "lua", "numpy", "python", *(f"python-{name}" for name in (
    "argparse", "binascii", "codecs", "collections", "compression", "datetime", "io",
    "pathlib", "random", "shlex"))]
ENV = {**os.environ, "ZIRAN_ROOT": str(SDK)}


def compile_image(source, image, folder):
    return subprocess.run([COMPILER, "build", source, "--target", "zx", "-o", image],
                          cwd=folder, env=ENV, capture_output=True, text=True)


def main():
    entries = []
    for manifest in sorted((SDK / "modules").glob("*/zx-package.json")):
        for name, entry in json.loads(manifest.read_text())["entries"].items():
            if entry.get("kind", "library") == "library":
                entries.append((manifest.parent, name, entry["source"]))
    failures = []
    with tempfile.TemporaryDirectory(prefix="ziran-all-images-") as directory:
        work = Path(directory)

        def build(entry):
            folder, name, source = entry
            image = work / f"{folder.name}__{name}.zx"
            result = compile_image(source, image, folder)
            return image.name, result

        images = []
        with ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
            for image, result in pool.map(build, entries):
                if result.returncode:
                    failures.append(f"{image}: {result.stderr.strip()[-400:]}")
                else:
                    images.append(image)
        engine = subprocess.run(
            ["node", "--experimental-transform-types", Path(__file__).with_name("web_engine.mjs"),
             *(work / image for image in images)], env=ENV, capture_output=True, text=True)
        if engine.returncode:
            failures.append(engine.stderr.strip()[:1500])  # The reason comes before the stack.
        elif json.loads(engine.stdout) != WASM_ONLY:
            failures.append("packages that need the Wasm C executor on the web: " + engine.stdout)
        orders = {"forwards": images, "backwards": images[::-1],
                  "shuffled": random.Random(1).sample(images, len(images))}
        for name, order in orders.items():
            source = work / f"{name}.ts"
            source.write_text("".join(f'import "./{image}";\n' for image in order) +
                              "export function main() {}\n")
            result = compile_image(source, source.with_suffix(".zx"), work)
            if result.returncode:
                failures.append(f"{name}: {result.stderr.strip()[-400:]}")
    if failures:
        sys.exit("\n".join(failures))
    print(f"PASS {len(images)} package images link in one program in {len(orders)} orders")


if __name__ == "__main__":
    main()
