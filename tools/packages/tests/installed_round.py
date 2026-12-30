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
import tarfile
import tempfile
import threading

SDK = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(SDK / "tools/packages"))
import zxpm

OWNER = "api/packages/ziran/generic"
JOBS = min(4, os.process_cpu_count() or 1)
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


def package_files(folder):
    return {path.relative_to(folder): zxpm.pkg_manifest.sha256_file(path)
            for path in folder.rglob("*") if path.is_file()}


def pinned_packages(folder):
    """Use only Git objects named by one SDK revision, including for sibling imports."""
    revision = zxpm.repository_commit(SDK)
    pins, packages = {}, {}
    for row in zxpm.git(SDK, "ls-tree", revision + ":modules").splitlines():
        mode, _, commit, name = row.split(maxsplit=3)
        if mode != "160000":
            continue
        source = SDK / "modules" / name
        if zxpm.git(source, "rev-parse", "--show-toplevel") != str(source):
            raise RuntimeError(f"missing module repository: {source}")
        if not zxpm.git(source, "ls-tree", commit, "zx-package.json"):
            continue
        target = folder / name
        target.mkdir(parents=True)
        with subprocess.Popen(["git", "-C", source, "archive", commit], stdout=subprocess.PIPE) as git:
            with tarfile.open(fileobj=git.stdout, mode="r|") as archive:
                archive.extractall(target, filter="data")
            if git.wait():
                raise RuntimeError(f"cannot read {source} at {commit}")
        pins[name] = commit
        packages[name] = zxpm.pkg_manifest.load_package(str(target))
    for name, package in packages.items():
        for dependency, expected in package.get("dependencies", {}).items():
            peer = dependency.removeprefix("ziran/")
            if pins.get(peer) != expected or packages[peer]["name"] != dependency:
                raise RuntimeError(f"{name} requires {dependency} at {expected}, got {pins.get(peer)}")
    return pins, packages, {name: package_files(folder / name) for name in pins}


def stage(package, registry, pins, manifests, originals):
    folder = registry.parent / "modules" / package
    commit = pins[package]
    launcher = str(SDK / "ziran")
    toolchain = zxpm.toolchain_info(launcher)
    build = toolchain["commit"]
    core_dirty = zxpm.toolchain_source_dirty(SDK)
    staged = registry / OWNER / package / f"{commit}+{build}"
    manifest = manifests[package]
    peers = {name: {"commit": value, "source": "sibling:" + name.split("/")[1]}
             for name, value in manifest.get("dependencies", {}).items()}
    publication, _ = zxpm.build_artifacts(str(folder), manifest, launcher, str(staged), commit, peers)
    # SDK HEAD may advance for other packages while these pinned inputs stay
    # unchanged. Check the actual launcher and compiler used by this build.
    after = zxpm.toolchain_info(launcher)
    if any(toolchain.get(key) != after.get(key) for key in ("ziran_sha256", "compiler_sha256")):
        raise RuntimeError(f"toolchain changed while building {package}")
    if core_dirty or zxpm.toolchain_source_dirty(SDK):
        toolchain["dirty"] = True
    changed = any(package_files(folder.parent / name) != originals[name]
                  for name in [package, *(peer.split("/")[1] for peer in peers)])
    publication.update(toolchain=toolchain, dirty=changed)
    data = (json.dumps(publication, sort_keys=True, indent=2) + "\n").encode()
    (staged / "manifest.json").write_bytes(data)
    return {"commit": commit, "build": build, "manifest_sha256": hashlib.sha256(data).hexdigest()}


def build_registry(manifests, registry, pins, originals):
    """Build each package after the packages it uses."""
    left = {name: {used.split("/")[1] for used in manifest.get("dependencies", {})}
            for name, manifest in manifests.items()}
    index, running = {}, {}
    with ThreadPoolExecutor(JOBS) as pool:
        while left or running:
            for name in [name for name, uses in left.items() if uses <= index.keys()]:
                del left[name]
                running[pool.submit(stage, name, registry, pins, manifests, originals)] = name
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
    with tempfile.TemporaryDirectory(prefix="ziran-round-") as directory:
        work = Path(directory)
        registry = work / "registry"
        pins, manifests, originals = pinned_packages(work / "modules")
        index = build_registry(manifests, registry, pins, originals)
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
