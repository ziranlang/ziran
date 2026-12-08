#!/usr/bin/env python3
"""End-to-end fixtures for the ZX package tooling.

The fixture builds real module checkouts with the current ./ziran, serves
an in-process Gitea-compatible generic registry, publishes through zxpm,
installs into a private SDK cache through update, and then proves the
failure paths: tampered bytes, truncated downloads and a broken latest
publication must fail without installing anything or disturbing a valid
lock.  Run it directly:

    python3 tools/packages/tests/e2e.py
"""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote


HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
TAO = os.path.dirname(os.path.dirname(TOOLS))
ZIRAN = os.path.join(TAO, "ziran")
ZXPM = os.path.join(TOOLS, "zxpm.py")

FAILURES = []


def check(condition, message):
    if condition:
        print("ok: %s" % message)
    else:
        FAILURES.append(message)
        print("FAIL: %s" % message)


class LocalRegistry:
    """A minimal in-process Gitea generic package registry."""

    def __init__(self):
        self.store = {}
        self.lock = threading.Lock()
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, *_args):
                pass

            def parts(self):
                prefix = "/api/packages/"
                if not self.path.startswith(prefix):
                    return None
                segments = self.path[len(prefix):].strip("/").split("/")
                if len(segments) != 5 or segments[1] != "generic":
                    return None
                return tuple(unquote(segment) for segment in segments)

            def do_GET(self):
                key = self.parts()
                data = None
                if key is not None:
                    with outer.lock:
                        data = outer.store.get(key)
                if data is None:
                    self.send_error(404)
                    return
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Length", str(len(data)))
                self.end_headers()
                self.wfile.write(data)

            def do_PUT(self):
                key = self.parts()
                length = int(self.headers.get("Content-Length", "0"))
                body = self.rfile.read(length)
                if key is None:
                    self.send_error(404)
                    return
                with outer.lock:
                    outer.store[key] = body
                self.send_response(201)
                self.send_header("Content-Length", "0")
                self.end_headers()

        self.server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    def url(self):
        host, port = self.server.server_address[:2]
        return "http://%s:%d" % (host, port)

    def put(self, owner, package, version, filename, data):
        with self.lock:
            self.store[(owner, "generic", package, version, filename)] = data

    def get(self, owner, package, version, filename):
        with self.lock:
            return self.store.get((owner, "generic", package, version, filename))

    def delete(self, owner, package, version, filename):
        with self.lock:
            self.store.pop((owner, "generic", package, version, filename), None)

    def close(self):
        self.server.shutdown()
        self.server.server_close()


def zxpm(arguments, expect_success=True, cwd=None):
    environment = dict(os.environ)
    environment.pop("ZIRAN_GITEA_TOKEN", None)
    result = subprocess.run(
        [sys.executable, ZXPM] + arguments,
        cwd=cwd,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        env=environment,
    )
    output = result.stdout.decode("utf-8", "replace") + result.stderr.decode("utf-8", "replace")
    if expect_success and result.returncode != 0:
        raise AssertionError("zxpm %s failed: %s" % (" ".join(arguments), output))
    if not expect_success and result.returncode == 0:
        raise AssertionError("zxpm %s unexpectedly succeeded" % " ".join(arguments))
    return output


def git(path, *arguments):
    result = subprocess.run(
        ["git", "-C", path] + list(arguments),
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if result.returncode != 0:
        raise AssertionError("git %s failed: %s" % (" ".join(arguments), result.stderr.decode()))
    return result.stdout.decode("utf-8", "replace").strip()


def make_module(path, package_manifest, files):
    os.makedirs(path, exist_ok=True)
    for name, content in sorted(files.items()):
        target = os.path.join(path, name)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        with open(target, "w", encoding="utf-8") as handle:
            handle.write(content)
    with open(os.path.join(path, ".gitignore"), "w", encoding="utf-8") as handle:
        handle.write("build/\n")
    with open(os.path.join(path, "zx-package.json"), "w", encoding="utf-8") as handle:
        json.dump(package_manifest, handle, indent=2, sort_keys=True)
        handle.write("\n")
    git(path, "init", "-q", "-b", "master")
    git(path, "add", "-A")
    git(
        path,
        "-c",
        "user.email=waozi@proton.me",
        "-c",
        "user.name=Waozi",
        "commit",
        "-q",
        "-m",
        "fixture: %s" % package_manifest["name"],
    )
    return git(path, "rev-parse", "HEAD")


def copy_sources(source_dir, suffix):
    files = {}
    for name in sorted(os.listdir(source_dir)):
        if name.endswith(suffix):
            with open(os.path.join(source_dir, name), "r", encoding="utf-8") as handle:
                files[name] = handle.read()
    return files


def sdk_tree(sdk, name, commit):
    owner, package = name.split("/", 1)
    return os.path.join(sdk, owner, package, commit)


def main():
    if not os.access(ZIRAN, os.X_OK):
        raise AssertionError("missing %s; build the compiler first" % ZIRAN)
    workspace = tempfile.mkdtemp(prefix="zxpm-e2e-")
    registry = LocalRegistry()
    try:
        modules = os.path.join(workspace, "tao", "modules")
        os.makedirs(modules)
        base = dict(registry=registry.url())

        bytes_commit = make_module(
            os.path.join(modules, "bytes"),
            {
                "format": 1,
                "name": "ziran/bytes",
                "entries": {"array": {"source": "array.ts", "kind": "library"}},
            },
            copy_sources(os.path.join(TAO, "modules", "bytes"), ".ts"),
        )
        text_sources = copy_sources(os.path.join(TAO, "modules", "text"), ".ts")
        text_commit = make_module(
            os.path.join(modules, "text"),
            {
                "format": 1,
                "name": "ziran/text",
                "entries": {
                    "utf8": {"source": "utf8.ts", "kind": "library"},
                    "concat": {"source": "concat.ts", "kind": "library"},
                },
                "dependencies": {"ziran/bytes": "latest"},
            },
            text_sources,
        )
        meshy_commit = make_module(
            os.path.join(modules, "meshy-module"),
            {
                "format": 1,
                "name": "ziran/meshy-module",
                "entries": {},
                "hosts": {"service": "service.json"},
                "assets": ["notes.md"],
            },
            {
                "service.json": json.dumps(
                    {
                        "prepare": "zx_meshy_prepare",
                        "native": {"sources": ["native.c"], "packages": []},
                    }
                )
                + "\n",
                "native.c": "int zx_meshy_prepare(void *runtime, void *platform) {\n"
                "  (void)runtime;\n  (void)platform;\n  return 0;\n}\n",
                "notes.md": "meshy asset\n",
            },
        )

        # peers: text resolves its latest dependency through the sibling checkout.
        peers = json.loads(
            zxpm(
                [
                    "peers",
                    "--root",
                    os.path.join(modules, "text"),
                    "--registry",
                    registry.url(),
                ]
            )
        )
        check(
            peers
            == [
                {
                    "name": "ziran/bytes",
                    "commit": bytes_commit,
                    "source": "sibling:bytes",
                    "dir": "bytes",
                }
            ],
            "peers resolves the sibling bytes checkout",
        )

        for name, directory, commit in (
            ("ziran/meshy-module", "meshy-module", meshy_commit),
            ("ziran/bytes", "bytes", bytes_commit),
            ("ziran/text", "text", text_commit),
        ):
            zxpm(
                [
                    "build",
                    "--root",
                    os.path.join(modules, directory),
                    "--registry",
                    registry.url(),
                    "--ziran",
                    ZIRAN,
                ]
            )
            check(
                os.path.isfile(
                    os.path.join(modules, directory, "build", "packages", commit, "manifest.json")
                ),
                "build staged %s" % name,
            )

        for directory in ("meshy-module", "bytes", "text"):
            zxpm(
                [
                    "publish",
                    "--root",
                    os.path.join(modules, directory),
                    "--registry",
                    registry.url(),
                ]
            )
        check(
            registry.get("ziran", "text", "latest", "manifest.json") is not None,
            "publish moved the text latest pointer",
        )

        # update installs the transitive closure and writes the lock.
        app = os.path.join(workspace, "app")
        os.makedirs(app)
        lock_path = os.path.join(app, "ziran-packages.lock")
        sdk = os.path.join(workspace, "sdk")
        output = zxpm(
            [
                "update",
                "--name",
                "ziran/text",
                "--name",
                "ziran/meshy-module",
                "--registry",
                registry.url(),
                "--sdk",
                sdk,
                "--lock",
                lock_path,
                "--ziran",
                ZIRAN,
            ],
            cwd=app,
        )
        with open(lock_path, "r", encoding="utf-8") as handle:
            lock = json.load(handle)
        check(sorted(lock["packages"]) == ["ziran/bytes", "ziran/meshy-module", "ziran/text"],
              "update locked the transitive closure")
        check(lock["packages"]["ziran/text"]["commit"] == text_commit, "lock pins text commit")
        check(lock["packages"]["ziran/meshy-module"]["dir"] == "meshy", "dir alias drops -module")
        text_tree = sdk_tree(sdk, "ziran/text", text_commit)
        check(os.path.isfile(os.path.join(text_tree, "utf8.zx")), "utf8.zx installed")
        check(
            os.path.isfile(os.path.join(text_tree, "utf8.zx.d.ts")),
            "utf8.zx.d.ts installed beside the image",
        )
        meshy_tree = sdk_tree(sdk, "ziran/meshy-module", meshy_commit)
        check(os.path.isfile(os.path.join(meshy_tree, "service.json")), "service.json installed")
        check(os.path.isfile(os.path.join(meshy_tree, "native.c")), "provider source installed")
        check(os.path.isfile(os.path.join(meshy_tree, "notes.md")), "asset installed")
        check("already present" not in output, "first update installs")

        output = zxpm(
            [
                "update",
                "--name",
                "ziran/text",
                "--registry",
                registry.url(),
                "--sdk",
                sdk,
                "--lock",
                lock_path,
                "--ziran",
                ZIRAN,
            ],
            cwd=app,
        )
        check("already present" in output, "locked update reuses the installed tree")

        zxpm(
            [
                "verify",
                "--directory",
                text_tree,
                "--ziran",
                ZIRAN,
            ]
        )
        check(True, "verify accepts the installed text tree")

        # a second text revision publishes cleanly and --latest moves the lock.
        with open(os.path.join(modules, "text", "utf8.ts"), "a", encoding="utf-8") as handle:
            handle.write("\n// fixture revision two\n")
        git(os.path.join(modules, "text"), "add", "-A")
        git(
            os.path.join(modules, "text"),
            "-c",
            "user.email=waozi@proton.me",
            "-c",
            "user.name=Waozi",
            "commit",
            "-q",
            "-m",
            "fixture: text revision two",
        )
        text_commit_two = git(os.path.join(modules, "text"), "rev-parse", "HEAD")
        zxpm(
            [
                "build",
                "--root",
                os.path.join(modules, "text"),
                "--registry",
                registry.url(),
                "--ziran",
                ZIRAN,
            ]
        )
        zxpm(["publish", "--root", os.path.join(modules, "text"), "--registry", registry.url()])
        output = zxpm(
            [
                "update",
                "--name",
                "ziran/text",
                "--registry",
                registry.url(),
                "--sdk",
                sdk,
                "--lock",
                lock_path,
                "--ziran",
                ZIRAN,
            ],
            cwd=app,
        )
        with open(lock_path, "r", encoding="utf-8") as handle:
            lock = json.load(handle)
        check(
            lock["packages"]["ziran/text"]["commit"] == text_commit,
            "locked update ignores a newer latest",
        )
        output = zxpm(
            [
                "update",
                "--name",
                "ziran/text",
                "--latest",
                "--registry",
                registry.url(),
                "--sdk",
                sdk,
                "--lock",
                lock_path,
                "--ziran",
                ZIRAN,
            ],
            cwd=app,
        )
        with open(lock_path, "r", encoding="utf-8") as handle:
            lock = json.load(handle)
        check(
            lock["packages"]["ziran/text"]["commit"] == text_commit_two,
            "--latest moves the lock to the new commit",
        )

        original_image = registry.get("ziran", "text", text_commit_two, "utf8.zx")

        # tampering must fail the whole update without installing anything.
        tampered = bytearray(original_image)
        tampered[len(tampered) // 2] ^= 0xFF
        registry.put("ziran", "text", text_commit_two, "utf8.zx", bytes(tampered))
        tamper_sdk = os.path.join(workspace, "sdk-tamper")
        tamper_output = zxpm(
            [
                "update",
                "--name",
                "ziran/text",
                "--registry",
                registry.url(),
                "--sdk",
                tamper_sdk,
                "--ziran",
                ZIRAN,
            ],
            cwd=app,
            expect_success=False,
        )
        check("mismatch" in tamper_output, "tampered image fails with a hash mismatch")
        check(
            not os.path.exists(sdk_tree(tamper_sdk, "ziran/text", text_commit_two)),
            "tampered image installs nothing",
        )
        registry.put("ziran", "text", text_commit_two, "utf8.zx", original_image)

        # truncation is the same refusal path.
        registry.put(
            "ziran",
            "text",
            text_commit_two,
            "utf8.zx",
            original_image[: len(original_image) // 2],
        )
        truncated_sdk = os.path.join(workspace, "sdk-truncated")
        truncated_output = zxpm(
            [
                "update",
                "--name",
                "ziran/text",
                "--registry",
                registry.url(),
                "--sdk",
                truncated_sdk,
                "--ziran",
                ZIRAN,
            ],
            cwd=app,
            expect_success=False,
        )
        check("mismatch" in truncated_output, "truncated image fails with a hash mismatch")
        check(
            not os.path.exists(sdk_tree(truncated_sdk, "ziran/text", text_commit_two)),
            "truncated image installs nothing",
        )
        registry.put("ziran", "text", text_commit_two, "utf8.zx", original_image)

        # a broken latest publication (missing entry image) must fail loudly
        # and leave the existing lock and installed tree untouched.
        broken_commit = "f" * 40
        manifest = json.loads(registry.get("ziran", "text", "latest", "manifest.json"))
        manifest["commit"] = broken_commit
        broken = (json.dumps(manifest, sort_keys=True, indent=2) + "\n").encode("utf-8")
        registry.put("ziran", "text", broken_commit, "manifest.json", broken)
        registry.put("ziran", "text", "latest", "manifest.json", broken)
        before_lock = open(lock_path, "rb").read()
        broken_output = zxpm(
            [
                "update",
                "--name",
                "ziran/text",
                "--latest",
                "--registry",
                registry.url(),
                "--sdk",
                sdk,
                "--lock",
                lock_path,
                "--ziran",
                ZIRAN,
            ],
            cwd=app,
            expect_success=False,
        )
        check(
            "registry lacks" in broken_output or "no manifest" in broken_output,
            "broken latest fails loudly",
        )
        check(
            open(lock_path, "rb").read() == before_lock,
            "broken latest leaves the lock untouched",
        )
        check(
            os.path.isfile(os.path.join(sdk_tree(sdk, "ziran/text", text_commit_two), "utf8.zx")),
            "broken latest leaves the installed tree untouched",
        )
        registry.put("ziran", "text", "latest", "manifest.json", registry.get("ziran", "text", text_commit_two, "manifest.json"))
        registry.delete("ziran", "text", broken_commit, "manifest.json")

        # republishing identical bytes is a clean no-op.
        output = zxpm(["publish", "--root", os.path.join(modules, "text"), "--registry", registry.url()])
        check("verified ziran/text@" in output, "republish verifies existing bytes")
        check("published latest -> ziran/text@" in output, "republish rewrites the latest pointer")

        print()
        if FAILURES:
            print("e2e: %d checks FAILED" % len(FAILURES))
            for failure in FAILURES:
                print("  - %s" % failure)
            return 1
        print("e2e: all checks passed")
        return 0
    finally:
        registry.close()
        shutil.rmtree(workspace, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
