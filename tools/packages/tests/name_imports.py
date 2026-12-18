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
        '  zxv_export("Bit", zxv_import("test/bits/extra.c", "zx_extra_bit"),\n'
        '             "() => string");\n'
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
    finally:
        for cache in cache_roots([workspace, parent / "moved"]):
            shutil.rmtree(cache, ignore_errors=True)

print("PASS dependency sources resolve by package name and follow relocation")
