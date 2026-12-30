#!/usr/bin/env python3
"""Install random selections of the packages at the recorded pins, build and run them.

Needs a committed tree whose packages pin each other coherently, such as a release
candidate. It builds every package once, serves them on 127.0.0.1 in a private network
namespace and leaves the published registry alone.

Run: python3 tools/packages/tests/installed_round.py [--count 100] [--seed 12] [--each]
"""
import argparse
from collections import Counter
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
import functools
import hashlib
import http.server
import json
import os
from pathlib import Path
import random
import shutil
import subprocess
import sys
import tempfile
import threading

SDK = Path(__file__).resolve().parents[3]
OWNER = "api/packages/ziran/generic"
JOBS = min(6, os.cpu_count() or 1)
# The import name of each Python library and the package that holds it.
PYTHON = {
    "PIL": "pillow", "argparse": "python-argparse", "base64": "python-binascii",
    "collections": "python-collections", "colorsys": "python-colorsys", "csv": "python-csv",
    "datetime": "python-datetime", "difflib": "python-difflib", "functools": "python-itertools",
    "hashlib": "python", "hmac": "python", "html": "python-html", "io": "python-io",
    "itertools": "python-itertools", "numpy": "numpy", "pathlib": "python-pathlib",
    "random": "python-random", "re": "python-re", "requests": "requests",
    "secrets": "python-random", "shlex": "python-shlex", "statistics": "python-statistics",
    "struct": "python-struct", "textwrap": "python-string", "tkinter": "tkinter",
    "urllib.parse": "python-urllib", "yaml": "pyyaml", "zlib": "python-compression"}


def head(folder):
    return subprocess.run(["git", "-C", str(folder), "rev-parse", "HEAD"], check=True,
                          capture_output=True, text=True).stdout.strip()


def stage(package, registry):
    folder = SDK / "modules" / package
    # Stage outside the package. Otherwise an untracked build/packages directory
    # makes the package and its consumers dirty during the registry build.
    commit, build = head(folder), head(SDK)
    staged = registry / OWNER / package / f"{commit}+{build}"
    result = subprocess.run(
        [sys.executable, str(SDK / "tools/packages/zxpm.py"), "build", "--root", str(folder), "--out", str(staged),
         "--ziran", str(SDK / "ziran")], cwd=SDK, capture_output=True, text=True)
    if result.returncode:
        sys.exit(f"cannot build ziran/{package}: {(result.stdout + result.stderr)[-1500:]}")
    digest = hashlib.sha256((staged / "manifest.json").read_bytes()).hexdigest()
    return {"commit": commit, "build": build, "manifest_sha256": digest}


def build_registry(manifests, registry):
    """Build each package after the packages it uses."""
    left = {name: {used.split("/")[1] for used in manifest.get("dependencies", {})}
            for name, manifest in manifests.items()}
    index, running = {}, {}
    with ThreadPoolExecutor(JOBS) as pool:
        while left or running:
            for name in [name for name, uses in left.items() if uses <= index.keys()]:
                del left[name]
                running[pool.submit(stage, name, registry)] = name
            if not running:
                sys.exit(f"packages that use each other: {', '.join(sorted(left))}")
            for future in wait(running, return_when=FIRST_COMPLETED).done:
                index[running.pop(future)] = future.result()
    latest = registry / OWNER / "zx-index/1/latest.json"
    latest.parent.mkdir(parents=True)
    latest.write_text(json.dumps({"format": 1, "generation": 1, "packages": index}) + "\n")
    return index


def programs(manifests, count, seed, each):
    entries = [(name, entry) for name, manifest in sorted(manifests.items())
               for entry, value in sorted(manifest["entries"].items())
               if value.get("kind") == "library"]
    if each:
        yield from ((f"one-{name}-{entry}", "ts", [(name, entry)]) for name, entry in entries)
        return
    choose = random.Random(seed)
    for i in range(count):
        language = ("ts", "ts", "ts", "lua", "py")[i % 5]
        if language == "py":
            names = choose.sample(sorted(PYTHON), choose.choice([2, 3, 5, 10]))
            selection = [(PYTHON[name], name) for name in names]
        else:
            selection = choose.sample(entries, choose.choice([2, 3, 5, 10]))
        yield f"mix{i:03d}-{language}", language, selection


def program(language, selection):
    names = [f"ziran/{package}" if entry == package else f"ziran/{package}/{entry}"
             for package, entry in selection]
    if language == "ts":
        used = ", ".join(f"typeof m{i}" for i in range(len(names)))
        return ("".join(f'import * as m{i} from "{name}";\n' for i, name in enumerate(names)) +
                'import { print } from "ziran";\nexport function main() {\n'
                f"  const all: any[] = [{used}];\n"
                "  print(JSON.stringify(JSON.parse('{\"ok\":[1,2]}')), all.length);\n}\n")
    if language == "lua":
        return ("".join(f'local m{i} = require("{name}")\n' for i, name in enumerate(names)) +
                f'print("ok", {len(names)})\n')
    return ("import json\n" +
            "".join(f"import {entry} as m{i}\n" for i, (_, entry) in enumerate(selection)) +
            "print(json.dumps(json.loads('{\"ok\": [1, 2]}')))\n")


def check(job, work, index, environment):
    name, language, selection = job
    folder = work / name
    folder.mkdir()
    source = f"main.{language}"
    (folder / "ziran.toml").write_text(
        f'[app]\nid = "test/{name}"\nsource = "{source}"\n\n[dependencies]\n' +
        "".join(f'"ziran/{package}" = "{index[package]["commit"]}"\n'
                for package in sorted({package for package, _ in selection})))
    (folder / source).write_text(program(language, selection))
    result = None
    for step in (["update"], ["install"], ["build", source, "-o", "app.zx"], ["run", "app.zx"]):
        try:
            result = subprocess.run([str(SDK / "ziran"), *step], cwd=folder, env=environment,
                                    capture_output=True, text=True, timeout=300)
        except subprocess.TimeoutExpired:
            return name, f"{step[0]} timed out"
        if result.returncode:
            return name, f"{step[0]}: {(result.stdout + result.stderr).strip()[-400:]}"
    shutil.rmtree(folder)
    return name, None if "ok" in result.stdout else f"printed {result.stdout[-100:]!r}"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--count", type=int, default=100)
    parser.add_argument("--seed", type=int, default=12)
    parser.add_argument("--each", action="store_true", help="install each entry by itself")
    options = parser.parse_args()
    if not os.environ.get("ZIRAN_ROUND_PRIVATE"):
        os.environ["ZIRAN_ROUND_PRIVATE"] = "1"
        os.execvp("unshare", ["unshare", "-rn", sys.executable, *sys.argv])
    subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
    manifests = {path.parent.name: json.loads(path.read_text())
                 for path in sorted((SDK / "modules").glob("*/zx-package.json"))}
    with tempfile.TemporaryDirectory(prefix="ziran-round-") as directory:
        work = Path(directory)
        registry = work / "registry"
        index = build_registry(manifests, registry)
        handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=registry)
        handler.func.log_message = lambda *_: None
        server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        environment = {**os.environ, "XDG_CACHE_HOME": str(work / "cache"),
                       "ZIRAN_REGISTRY": f"http://127.0.0.1:{server.server_port}",
                       "ZX_NAMESPACE_ROOT": str(work), "SDL_AUDIODRIVER": "dummy",
                       "HARMONY_DESKTOP_RECOVERY": "0"}
        for name in ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS"):
            environment.pop(name, None)
        results = Counter()
        with ThreadPoolExecutor(JOBS) as pool:
            jobs = programs(manifests, options.count, options.seed, options.each)
            for name, fault in pool.map(
                    lambda job: check(job, work, index, environment), jobs):
                results[fault is None] += 1
                if fault:
                    print(f"FAIL {name}: {fault}", flush=True)
        server.shutdown()
    print(f"{results[True]} of {sum(results.values())} installed programs run")
    return 1 if results[False] else 0


if __name__ == "__main__":
    sys.exit(main())
