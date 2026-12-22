#!/usr/bin/env python3
"""A source link replaces stale installed images; unlinking restores validation."""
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


def install_stamp(lock):
    return hashlib.sha256(
        b"modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n" + lock.read_bytes()).hexdigest()


with tempfile.TemporaryDirectory(prefix="ziran-local-links-") as directory:
    root = Path(directory)
    source = root / "source"
    source.mkdir()
    manifest = {"format": 1, "name": "test/linked", "entries": {
        "value": {"source": "value.ts", "kind": "library"}}}
    (source / "zx-package.json").write_text(json.dumps(manifest))
    (source / "value.ts").write_text(
        'export function value(): string { return "current source"; }\n')
    (root / "main.ts").write_text(
        'import {print} from "ziran"; import {value} from "test/linked/value";\n'
        'export function main() { print(value()); }\n')
    (root / "ziran.toml").write_text(
        '[app]\nsource="main.ts"\n[dependencies]\n"test/linked"="latest"\n')
    links = root / "ziran.local.toml"
    links.write_text('[links]\n"test/linked"=' + json.dumps(str(source)) + '\n')
    modules = root / "modules"
    (modules / "test").mkdir(parents=True)
    image = modules / "test/linked.zx"
    image.write_bytes(b"ZX03 obsolete published image\n")
    metadata = {"entries": {"value": {"file": "value.zx"}}}
    encoded = json.dumps(metadata).encode()
    lock = {"format": 3, "dependencies": {"test/linked": "latest"}, "packages": {
        "test/linked": {"commit": "1" * 40, "entries": metadata["entries"],
                        "manifest_sha256": hashlib.sha256(encoded).hexdigest(),
                        "files": {"value.zx": digest(image)}}}}
    lock_path = root / "ziran.lock"
    lock_path.write_text(json.dumps(lock))
    stamp = install_stamp(lock_path)
    (modules / ".ziran-installed").write_text(stamp)
    # Match the normal project cache location, including XDG overrides. The
    # compiler hashes the resolved root, so resolve here too: temporary
    # directories may sit behind a symlink.
    cache_root = Path(os.environ.get("XDG_CACHE_HOME", str(Path.home() / ".cache")))
    project_cache = cache_root / "ziran/projects" / hashlib.sha256(
        os.path.realpath(root).encode()).hexdigest()
    cache = project_cache / "packages" / stamp / "test/linked"
    cache.mkdir(parents=True)
    (cache / "manifest.json").write_bytes(encoded)
    try:
        result = subprocess.run([str(SDK / "ziran"), "run", "main.ts"], cwd=root,
                                capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        assert result.stdout.strip() == "current source", result.stdout
        assert image.read_bytes() == b"ZX03 obsolete published image\n"
        # The linked manifest must still identify the requested package.
        (source / "zx-package.json").write_text(json.dumps(dict(manifest, name="test/wrong")))
        result = subprocess.run([str(SDK / "ziran"), "check", "main.ts"], cwd=root,
                                capture_output=True, text=True)
        assert result.returncode != 0 and "points to another package" in result.stderr, result.stderr
        (source / "zx-package.json").write_text(json.dumps(manifest))
        links.write_text("[links]\n")
        result = subprocess.run([str(SDK / "ziran"), "check", "main.ts"], cwd=root,
                                capture_output=True, text=True)
        assert result.returncode != 0 and "invalid ZX01 package image header" in result.stderr, result.stderr
        # A linked package supplies its Android service through any link path:
        # absolute, relative, or through a symlink. The lock pins it, so the
        # descriptor must come from the link and not from the snapshot.
        (source / "speech").mkdir()
        (source / "speech/service.json").write_text(json.dumps(
            {"prepare": "speech_prepare", "android": {"sources": ["speech.c"]}}))
        (source / "speech/speech.c").write_text("void speech_prepare(void) {}\n")
        alias = root / "alias"
        alias.symlink_to(source, target_is_directory=True)
        (root / "main.ts").write_text(
            'import {service} from "ziran";\n'
            'export function main() { service("speech")("hello"); }\n')
        (root / "ziran.toml").write_text(
            '[app]\nsource="main.ts"\n[dependencies]\n"test/linked"="latest"\n'
            '[entries.android]\nspeech="test/linked/speech/service.json"\n')
        for link in (str(source), "source", "alias"):
            links.write_text('[links]\n"test/linked"=' + json.dumps(link) + '\n')
            output = root / "android"
            shutil.rmtree(output, ignore_errors=True)
            output.mkdir()
            for command in (["build", "main.ts", "-o", "main.zx"],
                            ["services", "main.zx", "--sdk-from", ".", "--target", "android",
                             "-o", str(output)]):
                result = subprocess.run([str(SDK / "build/ziran-compile"), *command], cwd=root,
                                        capture_output=True, text=True,
                                        env={**os.environ, "ZIRAN_ROOT": str(SDK)})
                assert result.returncode == 0, (link, command[0], result.stderr)
            sources = (output / "services.sources").read_text().splitlines()
            assert os.path.realpath(source / "speech/speech.c") in sources, (link, sources)
        # A ziran/host linked from outside the SDK is the only one in the program:
        # its service registry must not meet the SDK's own copy.
        host = root / "packages/host"
        shutil.copytree(SDK / "modules/host", host, ignore=shutil.ignore_patterns(".git"))
        (source / "zx-package.json").write_text(json.dumps(
            dict(manifest, hosts={"service": "echo/service.json"})))
        (source / "echo").mkdir()
        (source / "echo/service.json").write_text(json.dumps(
            {"prepare": "echo_prepare", "native": {"sources": ["echo.c"]},
             "android": {"sources": ["echo.c"]}}))
        (source / "echo/echo.c").write_text(
            '#include "services.h"\n'
            'static ZxValue echo(ZxRuntime *r, void *data, ZxValue request) {\n'
            '  (void)r; (void)data; return request;\n}\n'
            'void echo_prepare(ZxRuntime *r, void *platform) {\n'
            '  (void)platform; zx_register_service(r, "echo", echo, NULL, NULL);\n}\n')
        (root / "main.ts").write_text(
            'import {print, service} from "ziran"; import {service as bound} from "ziran/host";\n'
            'export function main() { print(service("echo")("hello"), bound("echo")("again")); }\n')
        (root / "ziran.toml").write_text(
            '[app]\nsource="main.ts"\n[dependencies]\n"test/linked"="latest"\n"ziran/host"="latest"\n')
        links.write_text('[links]\n"test/linked"="source"\n"ziran/host"="packages/host"\n')
        lock["dependencies"]["ziran/host"] = "latest"
        lock["packages"]["ziran/host"] = {"commit": "2" * 40, "entries": {}, "files": {},
                                          "manifest_sha256": "0" * 64}
        lock_path.write_text(json.dumps(lock))
        (modules / ".ziran-installed").write_text(install_stamp(lock_path))
        env = {**os.environ, "ZIRAN_ROOT": str(SDK)}
        compiler = str(SDK / "build/ziran-compile")
        output = root / "android"
        for command in ([compiler, "build", "main.ts", "--target", "native", "-o", "program"],
                        [compiler, "build", "main.ts", "-o", "main.zx"],
                        [compiler, "services", "main.zx", "--sdk-from", ".", "--target",
                         "android", "-o", str(output)]):
            result = subprocess.run(command, cwd=root, capture_output=True, text=True, env=env)
            assert result.returncode == 0, (command, result.stderr)
        result = subprocess.run([str(root / "program")], capture_output=True, text=True)
        assert (result.returncode, result.stdout) == (0, "hello again\n"), result
        registries = {line for line in (output / "services.sources").read_text().splitlines()
                      if line.endswith("/host/services.c")}
        assert registries == {os.path.realpath(host / "services.c")}, registries
    finally:
        shutil.rmtree(project_cache)
print("PASS source links replace obsolete images; linked manifests and unlinked images remain checked")
