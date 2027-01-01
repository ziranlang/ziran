#!/usr/bin/env python3
"""After many changes a project's folders hold what one fresh build leaves, also after a kill."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile
import time

SDK = Path(__file__).resolve().parents[1]
GIT = ["git", "-c", "user.name=test", "-c", "user.email=test@example.org",
       "-c", "init.defaultBranch=master"]


def start(folder, cache, *args):
    return subprocess.Popen([str(SDK / "ziran"), *args], cwd=folder, text=True,
                            env={**os.environ, "XDG_CACHE_HOME": str(cache),
                                 "ZIRAN_REGISTRY": "http://127.0.0.1:9"},
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT)


def ziran(folder, cache, *args):
    process = start(folder, cache, *args)
    output = process.communicate()[0]
    assert process.returncode == 0, output
    return output


def release(folder, number, extra):
    """Commit version NUMBER of a package; its second file only exists in some versions."""
    folder.mkdir(exist_ok=True)
    (folder / "value.ts").write_text(f"export function value(): number {{ return {number}; }}\n")
    (folder / "extra.txt").unlink(missing_ok=True)
    if extra:
        (folder / "extra.txt").write_text(str(number))
    (folder / "zx-package.json").write_text(json.dumps({
        "format": 1, "name": f"test/{folder.name}", "dependencies": {},
        "entries": {"value": {"source": "value.ts", "kind": "library"}}}))
    if not (folder / ".git").exists():
        subprocess.run([*GIT, "init", "-q"], cwd=folder, check=True)
    for command in (["add", "-A"], ["commit", "-qm", str(number)]):
        subprocess.run([*GIT, *command], cwd=folder, check=True)
    return subprocess.run([*GIT, "rev-parse", "HEAD"], cwd=folder, check=True,
                          capture_output=True, text=True).stdout.strip()


def project(folder, pins):
    folder.mkdir(exist_ok=True)
    (folder / "ziran.toml").write_text(
        '[app]\nid = "test/app"\nsource = "main.ts"\n[dependencies]\n'
        + "".join(f'"test/{name}" = "{commit}"\n' for name, commit in pins.items())
        + "[sources]\n" + "".join(f'"test/{name}" = "../{name}"\n' for name in pins))
    (folder / "main.ts").write_text(
        'import { print } from "ziran";\nimport { value } from "test/one/value";\n'
        "export function main() { print(value()); }\n")


def contents(folder):
    return {path.relative_to(folder).as_posix(): hashlib.sha256(path.read_bytes()).hexdigest()
            if path.is_file() else None for path in folder.rglob("*")}


with tempfile.TemporaryDirectory(prefix="ziran-folders-") as directory:
    work = Path(os.path.realpath(directory))
    cache = work / "cache"
    app = work / "app"
    old = (cache / "ziran/projects" / hashlib.sha256(os.fsencode(app)).hexdigest()
           / "packages/old/test/one")
    old.mkdir(parents=True)
    for number in range(4):
        pins = {"one": release(work / "one", number, number % 2)}
        if number == 1:
            pins["two"] = release(work / "two", number, True)
        project(app, pins)
        ziran(app, cache, "update")
    assert not old.exists(), "the copies of the old layout are still there"
    fresh = work / "fresh"
    project(fresh, pins)
    ziran(fresh, cache, "update")
    assert contents(app / "modules") == contents(fresh / "modules")

    for delay in (0.01, 0.03, 0.05, 0.08, 0.12, 0.2):
        number += 1
        pins["one"] = release(work / "one", number, number % 2)
        project(app, pins)
        process = start(app, cache, "update")
        time.sleep(delay)
        process.kill()
        process.communicate()
    together = [start(app, cache, "update") for _ in range(2)]
    for process in together:
        output = process.communicate()[0]
        assert process.returncode == 0, output
    project(fresh, pins)
    ziran(fresh, cache, "update")
    assert contents(app / "modules") == contents(fresh / "modules")
    assert ziran(app, cache, "run", "main.ts").split() == [str(number)]
print("PASS modules/ holds one version of each package, after changes, kills and two installs at once")
