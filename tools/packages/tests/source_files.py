#!/usr/bin/env python3
"""A package locked as source gives its files by package name, checked against the lock."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

SDK = Path(__file__).resolve().parents[3]
GIT = ["git", "-c", "user.name=test", "-c", "user.email=test@example.org",
       "-c", "init.defaultBranch=master"]


def ziran(folder, *args, ok=True, cache):
    environment = {**os.environ, "XDG_CACHE_HOME": str(cache),
                   "ZIRAN_REGISTRY": "http://127.0.0.1:9"}
    result = subprocess.run([str(SDK / "ziran"), *args], cwd=folder, env=environment,
                            capture_output=True, text=True)
    assert (result.returncode == 0) == ok, result.stdout + result.stderr
    return result.stdout if ok else result.stderr


def repository(work, name, entries, files, dependencies=None):
    folder = work / name
    folder.mkdir()
    for file, text in files.items():
        (folder / file).write_text(text)
    (folder / "zx-package.json").write_text(json.dumps({
        "format": 1, "name": f"ziran/{name}", "dependencies": dependencies or {},
        "entries": {entry: {"source": source, "kind": "library"}
                    for entry, source in entries.items()}}))
    for command in (["init", "-q"], ["add", "-A"], ["commit", "-qm", "test"]):
        subprocess.run([*GIT, *command], cwd=folder, check=True)
    return subprocess.run([*GIT, "rev-parse", "HEAD"], cwd=folder, check=True,
                          capture_output=True, text=True).stdout.strip()


def project(work, name, pins, source="main.ts"):
    folder = work / name
    folder.mkdir()
    (folder / "ziran.toml").write_text(
        f'[app]\nid = "test/{name}"\nsource = "{source}"\n[dependencies]\n'
        + "".join(f'"ziran/{pin}" = "{commit}"\n' for pin, commit in pins.items())
        + "[sources]\n" + "".join(f'"ziran/{pin}" = "../{pin}"\n' for pin in pins))
    return folder


def modules(folder, image, cache):
    return [m["id"] for m in json.loads(
        ziran(folder, "inspect", image, "--details", cache=cache))["modules"]]


with tempfile.TemporaryDirectory(prefix="ziran-source-files-") as directory:
    work = Path(os.path.realpath(directory))
    cache = work / "cache"
    inner = "package://ziran/inner/count.c"
    pins = {}
    pins["inner"] = repository(work, "inner", {"inner": "inner.ts"}, {
        "count.c": "#include <ziran_value.h>\nstatic double calls;\n"
                   "zx_value next(void) { return zxv_number(++calls); }\n",
        "inner.ts": 'import { next } from "./count.c";\n'
                    "export function inner(): any { return (next as any)(); }\n"})
    pins["outer"] = repository(work, "outer", {"outer": "outer.ts"}, {
        "outer.c": "#include <ziran_value.h>\n"
                   'zx_value outer_next(void) { return zxv_call0(zxv_import('
                   '"ziran/inner/count.c", "next")); }\n',
        "outer.ts": 'import { outer_next } from "./outer.c";\n'
                    "export function outer(): any { return (outer_next as any)(); }\n"},
        {"ziran/inner": pins["inner"]})

    app = project(work, "app", pins)
    (app / "main.ts").write_text(
        'import { print } from "ziran";\nimport { inner } from "ziran/inner/inner";\n'
        'import { outer } from "ziran/outer/outer";\nimport { next } from "ziran/inner/count.c";\n'
        "export function main() { print(inner(), outer(), (next as any)()); }\n")
    ziran(app, "update", cache=cache)
    assert not (app / "ziran.local.toml").exists()
    assert ziran(app, "run", "main.ts", cache=cache).split() == ["1", "2", "3"]
    ziran(app, "build", "main.ts", "-o", "main.zx", cache=cache)
    assert modules(app, "main.zx", cache).count(inner) == 1
    print("PASS a file of a package locked as source resolves by package name")

    # An image that holds the same file shares the locked source's state.
    holder = work / "holder"
    holder.mkdir()
    (holder / "zx-package.json").write_text(json.dumps({
        "format": 1, "name": "test/holder", "dependencies": {"ziran/inner": pins["inner"]},
        "entries": {"holder": {"source": "holder.ts", "kind": "library"}}}))
    (holder / "holder.ts").write_text(
        'import { inner } from "ziran/inner/inner";\n'
        "export function held(): any { return inner(); }\n")
    ziran(holder, "build", "holder.ts", "-o", str(app / "holder.zx"), cache=cache)
    lines = ['import { held } from "./holder.zx";\n', 'import { outer } from "ziran/outer/outer";\n']
    for order in (lines, lines[::-1]):
        (app / "mix.ts").write_text(
            "".join(order) + 'import { print } from "ziran";\n'
            "export function main() { print((held as any)(), outer()); }\n")
        ziran(app, "build", "mix.ts", "-o", "mix.zx", cache=cache)
        assert modules(app, "mix.zx", cache).count(inner) == 1
        assert ziran(app, "run", "mix.zx", cache=cache).split() == ["1", "2"]
    print("PASS an image and a source lock of one package share its files")

    (app / "main.py").write_text(
        "from ziran.outer.outer import outer\n"
        "print(outer())\n")
    (app / "main.lua").write_text(
        'local count = require("ziran/inner/count.c")\nprint(count.next())\n')
    for name in ("main.py", "main.lua"):
        assert ziran(app, "run", name, cache=cache).split() in (["1"], ["1.0"]), name
    print("PASS Python and Lua reach a source package's files")

    (app / "missing.ts").write_text(
        'import { next } from "ziran/inner/other.c";\nexport function main() { next(); }\n')
    error = ziran(app, "run", "missing.ts", ok=False, cache=cache)
    assert "ziran/inner has no file other.c in ziran.lock" in error, error
    (app / "outside.ts").write_text(
        'import { next } from "ziran/inner/../outer/outer.c";\nexport function main() {}\n')
    ziran(app, "run", "outside.ts", ok=False, cache=cache)
    installed = [p for p in cache.rglob("count.c") if p.is_file()]
    assert installed
    for path in installed:
        path.chmod(0o644)
        path.write_text(path.read_text().replace("++calls", "--calls"))
    error = ziran(app, "run", "main.ts", ok=False, cache=cache)
    assert "count.c" in error and "SHA-256" in error, error
    print("PASS an unlisted or changed file is refused by name")
