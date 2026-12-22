#!/usr/bin/env python3
"""A dependency's non-entry sources resolve by package name inside the workspace."""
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
    return [base / "ziran/projects" / hashlib.sha256(
        os.path.realpath(root).encode()).hexdigest()
        for root in roots]


with tempfile.TemporaryDirectory(prefix="ziran-name-imports-") as directory:
    parent = Path(directory)
    workspace = parent / "workspace"
    app = workspace / "app"
    lib = workspace / "lib"
    for path in (app, lib):
        path.mkdir(parents=True)

    (lib / "zx-package.json").write_text(json.dumps(
        {"format": 1, "name": "test/bits", "entries": {
            "lib": {"source": "lib.c", "kind": "library"}}}))
    (lib / "lib.c").write_text(
        '#include <ziran_value.h>\n'
        '\n'
        'static void zx_module_init(void) {\n'
        '  zxv_export("Bit", zxv_import("test/bits/extra.c", "zx_extra_bit"));\n'
        '}\n')
    (lib / "extra.c").write_text(
        '#include <ziran_value.h>\n'
        '\n'
        'zx_value zx_extra_bit(void) {\n'
        '  return zxv_string("bit");\n'
        '}\n')
    (app / "main.ts").write_text(
        'import {print} from "ziran"; import {Bit} from "test/bits/lib";\n'
        'export function main() { print(Bit()); }\n')
    (app / "ziran.toml").write_text(
        '[app]\nsource="main.ts"\n[dependencies]\n"test/bits"="latest"\n')
    modules = app / "modules"
    (modules / "test").mkdir(parents=True)
    (modules / "test/bits.zx").write_bytes(b"ZX03 obsolete published image\n")
    write_lock(app, {"test/bits": "lib"})

    try:
        result = run_ziran(["link", "test/bits", "../lib"], cwd=app)
        assert result.returncode == 0, result.stderr

        # The name import resolves through the lock and its link, past the
        # obsolete published image, into the sibling's own sources.
        result = run_ziran(["run", "main.ts"], cwd=app)
        assert result.returncode == 0, result.stderr
        assert result.stdout.strip() == "bit", result.stdout

        # The resolution lives inside the workspace: it follows the move.
        moved = parent / "moved"
        workspace.rename(moved)
        app = moved / "app"
        result = run_ziran(["run", "main.ts"], cwd=app)
        assert result.returncode == 0, result.stderr
        assert result.stdout.strip() == "bit", result.stdout

        # A file the package does not have is a named error, not a search.
        (app / "main.ts").write_text(
            'import {print} from "ziran"; import {Bit} from "test/bits/missing.c";\n'
            'export function main() { print(Bit()); }\n')
        result = run_ziran(["run", "main.ts"], cwd=app)
        assert result.returncode != 0, result.stdout
        assert "does not exist" in result.stderr, result.stderr

        # A package checkout has no lock. Its sources reach the packages its
        # dependencies name, at any depth and through a cycle.
        checkouts = parent / "checkouts"
        chain = {"top": ["test/middle"], "middle": ["test/lower"], "lower": ["test/base"],
                 "base": ["test/middle"]}
        for name, needs in chain.items():
            (checkouts / name).mkdir(parents=True)
            (checkouts / name / "zx-package.json").write_text(json.dumps(
                {"format": 1, "name": f"test/{name}",
                 "dependencies": {need: "1" * 40 for need in needs},
                 "entries": {name: {"source": f"{name}.ts", "kind": "library"}}}))
            source = (f'import {{value as inner}} from "{needs[0]}/{needs[0].split("/")[1]}";\n'
                      f'export function {name}(): string {{ return inner() + " {name}"; }}\n'
                      f'export {{{name} as value}};\n')
            (checkouts / name / f"{name}.ts").write_text(
                source if name != "base" else
                'export function value(): string { return "base"; }\n')
        (checkouts / "top/try.ts").write_text(
            'import {print} from "ziran"; import {value} from "test/middle/middle";\n'
            'export function main() { print(value()); }\n')
        result = run_ziran(["run", "try.ts"], cwd=checkouts / "top")
        assert result.returncode == 0, result.stderr
        assert result.stdout.strip() == "base lower middle", result.stdout
    finally:
        for cache in cache_roots([workspace, parent / "moved", parent / "checkouts/top"]):
            shutil.rmtree(cache, ignore_errors=True)

print("PASS dependency sources resolve by package name and follow relocation")
