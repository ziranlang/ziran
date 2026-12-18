#!/usr/bin/env python3
"""Links stored relative to the project root survive relocating the workspace,
and a relative import into an undeclared second copy fails with a named error."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

SDK = Path(__file__).resolve().parents[3]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def write_lock(app, entries, stamp=True):
    encoded = {}
    packages = {}
    for name, entry in entries.items():
        metadata = {"entries": {entry: {"file": f"{entry}.zx"}}}
        image = app / "modules" / f"{name}.zx"
        encoded[name] = json.dumps(metadata).encode()
        packages[name] = {
            "commit": "1" * 40,
            "entries": metadata["entries"],
            "manifest_sha256": hashlib.sha256(encoded[name]).hexdigest(),
            "files": {f"{entry}.zx": digest(image)},
        }
    lock = {"format": 3, "dependencies": {name: "latest" for name in entries},
            "packages": packages}
    lock_path = app / "ziran.lock"
    lock_path.write_text(json.dumps(lock))
    if stamp:
        stamp_text = hashlib.sha256(
            b"modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n" + lock_path.read_bytes()
        ).hexdigest()
        (app / "modules" / ".ziran-installed").write_text(stamp_text)


def run_ziran(args, cwd):
    return subprocess.run([str(SDK / "ziran")] + args, cwd=cwd,
                          capture_output=True, text=True)


def cache_roots(roots):
    base = Path(os.environ.get("XDG_CACHE_HOME", str(Path.home() / ".cache")))
    return [base / "ziran/projects" / hashlib.sha256(str(root).encode()).hexdigest()
            for root in roots]


with tempfile.TemporaryDirectory(prefix="ziran-relocated-links-") as directory:
    parent = Path(directory)
    workspace = parent / "workspace"
    app = workspace / "app"
    lib = workspace / "lib"
    lib2 = workspace / "lib2"
    for path in (app, lib, lib2):
        path.mkdir(parents=True)

    (lib / "zx-package.json").write_text(json.dumps(
        {"format": 1, "name": "test/relocated", "entries": {
            "value": {"source": "value.ts", "kind": "library"}}}))
    (lib / "value.ts").write_text(
        'import {helper} from "../lib2/helper";\n'
        'export function value(): string { return "linked " + helper(); }\n')
    (lib2 / "zx-package.json").write_text(json.dumps(
        {"format": 1, "name": "test/second", "entries": {
            "helper": {"source": "helper.ts", "kind": "library"}}}))
    (lib2 / "helper.ts").write_text(
        'export function helper(): string { return "second"; }\n')
    (app / "main.ts").write_text(
        'import {print} from "ziran"; import {value} from "test/relocated/value";\n'
        'export function main() { print(value()); }\n')
    (app / "ziran.toml").write_text(
        '[app]\nsource="main.ts"\n[dependencies]\n'
        '"test/relocated"="latest"\n"test/second"="latest"\n')
    modules = app / "modules"
    (modules / "test").mkdir(parents=True)
    for name in ("test/relocated", "test/second"):
        (modules / f"{name}.zx").write_bytes(b"ZX03 obsolete published image\n")
    write_lock(app, {"test/relocated": "value", "test/second": "helper"})

    links = ""
    try:
        # The link writer stores the target relative to the project root.
        result = run_ziran(["link", "test/relocated", "../lib"], cwd=app)
        assert result.returncode == 0, result.stderr
        result = run_ziran(["link", "test/second", "../lib2"], cwd=app)
        assert result.returncode == 0, result.stderr
        links = (app / "ziran.local.toml").read_text()
        assert '"../lib"' in links and '"../lib2"' in links, links
        assert str(workspace) not in links, links

        # The linked workspace builds, then keeps building after relocation:
        # every module resolves inside the moved tree.
        result = run_ziran(["run", "main.ts"], cwd=app)
        assert result.returncode == 0, result.stderr
        assert result.stdout.strip() == "linked second", result.stdout
        moved = parent / "moved"
        workspace.rename(moved)
        app = moved / "app"
        result = run_ziran(["run", "main.ts"], cwd=app)
        assert result.returncode == 0, result.stderr
        assert result.stdout.strip() == "linked second", result.stdout

        # With the second package no longer declared, the same relative
        # import resolves to an undeclared second copy and is refused with
        # the package name instead of loading duplicate definitions.
        result = run_ziran(["unlink", "test/second"], cwd=app)
        assert result.returncode == 0, result.stderr
        (app / "ziran.toml").write_text(
            '[app]\nsource="main.ts"\n[dependencies]\n"test/relocated"="latest"\n')
        write_lock(app, {"test/relocated": "value"})
        result = run_ziran(["run", "main.ts"], cwd=app)
        assert result.returncode != 0, result.stdout
        assert "leaves package test/relocated" in result.stderr, result.stderr
    finally:
        for cache in cache_roots([workspace, parent / "moved"]):
            shutil.rmtree(cache, ignore_errors=True)

print("PASS links relocate with the workspace; undeclared second copies fail by name")
