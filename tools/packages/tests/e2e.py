#!/usr/bin/env python3
"""End-to-end fixture for the Ziran ZX package tooling.

The fixture runs the real zxpm commands in-process against a mock Gitea
registry that mirrors the two server behaviors zxpm depends on:
commit-addressed generic files refuse a repeated filename (HTTP 409),
and one new immutable latest.json generation names all packages owned by
the same registry namespace.

It builds real modules with the current checkout's ./ziran launcher and
proves the happy paths (peer resolution, build, publish, transitive
update, locking, verification, deliberate latest refresh) and every
failure path: tampered bytes, truncated downloads, a poisoned latest
pointer and a concurrently moved latest pointer must fail without
installing anything or disturbing a valid lock.
"""

import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
from email.message import Message

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SDK_ROOT = os.path.dirname(os.path.dirname(TOOLS))
ZIRAN = os.path.join(SDK_ROOT, "ziran")
REAL_MODULES = os.path.join(SDK_ROOT, "modules")

sys.dont_write_bytecode = True
sys.path.insert(0, TOOLS)

import registry as pkg_registry  # noqa: E402
import zxpm as zxpm_module  # noqa: E402


BYTES_MANIFEST = {
    "format": 1,
    "name": "ziran/bytes",
    "imageFormat": "ZX01",
    "description": "Generic bytes module for the package fixture.",
    "entries": {"array": {"source": "array.ts", "kind": "library"}},
}

TEXT_MANIFEST = {
    "format": 1,
    "name": "ziran/text",
    "description": "Generic text module for the package fixture.",
    "entries": {
        "utf8": {"source": "utf8.c", "kind": "library"},
        "concat": {"source": "concat.c", "kind": "library"},
    },
    "dependencies": {"ziran/bytes": "latest"},
}

MESHY_MANIFEST = {
    "format": 1,
    "name": "ziran/meshy-module",
    "description": "Host-only fixture module with provider material.",
    "entries": {},
    "hosts": {"service": "service.json"},
    "assets": ["notes.md"],
}

SERVICE_JSON = {"native": {"sources": ["native.c"]}}
NATIVE_C = "int meshy_fixture(void) { return 1; }\n"
NOTES_MD = "# meshy fixture\n\nHost and asset files for the e2e fixture.\n"


def fail(message):
    print("e2e: %s" % message, file=sys.stderr)
    sys.exit(1)


def check(condition, message):
    if not condition:
        fail(message)


class MockResponse:
    def __init__(self, body):
        self.body = body

    def __enter__(self):
        return self

    def __exit__(self, *unused):
        return False

    def read(self):
        return self.body


class LocalRegistry:
    """In-process Gitea with immutable generic package files."""

    def __init__(self):
        self.generic = {}
        self.conflict_index = False

    def index_key(self, owner):
        generations = [key for key in self.generic
                       if key[0] == owner and key[1] == "zx-index" and key[3] == "latest.json"]
        return max(generations, key=lambda key: int(key[2]), default=None)

    def latest(self, owner, package):
        key = self.index_key(owner)
        if key is None:
            return None
        row = json.loads(self.generic[key])["packages"].get(package)
        if row is None:
            return None
        version = row["commit"] if not row.get("build") else row["commit"] + "+" + row["build"]
        return self.get(owner, package, version, "manifest.json")

    def get(self, owner, package, version, filename):
        return self.generic.get((owner, package, version, filename))

    def handle(self, method, url, data):
        parsed = urllib.parse.urlsplit(url)
        segments = [urllib.parse.unquote(part) for part in parsed.path.split("/") if part]
        if (
            len(segments) == 7
            and segments[:2] == ["api", "packages"]
            and segments[3] == "generic"
        ):
            key = (segments[2], segments[4], segments[5], segments[6])
            if method == "GET":
                if key not in self.generic:
                    return 404, b""
                return 200, self.generic[key]
            if method == "PUT":
                if key in self.generic or (self.conflict_index and key[1] == "zx-index"):
                    return 409, b""  # immutable: repeated filenames are refused
                self.generic[key] = data
                return 201, b""
            return 405, b""
        return 404, b""

    def urlopen(self, request, timeout=None):
        status, body = self.handle(request.get_method(), request.full_url, request.data)
        if os.environ.get("ZXPM_E2E_TRACE"):
            print("TRACE %s %s -> %s" % (request.get_method(), request.full_url, status), file=sys.stderr)
        if status >= 400:
            raise urllib.error.HTTPError(
                request.full_url, status, "HTTP %d" % status, Message(), io.BytesIO(body)
            )
        return MockResponse(body)


def git(root, *arguments):
    result = subprocess.run(
        ["git"] + list(arguments), cwd=root, stdout=subprocess.PIPE, stderr=subprocess.PIPE
    )
    if result.returncode != 0:
        fail(
            "git %s failed: %s"
            % (arguments[0], result.stderr.decode("utf-8", "replace").strip())
        )
    return result.stdout.decode("utf-8", "replace").strip()


def commit_all(root, message):
    git(root, "add", "-A")
    git(
        root,
        "-c",
        "user.name=Waozi",
        "-c",
        "user.email=waozi@proton.me",
        "commit",
        "-q",
        "-m",
        message,
    )
    return git(root, "rev-parse", "HEAD")


def write_text(path, text):
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)


def make_git_module(root):
    git(root, "init", "-q", "-b", "master")
    write_text(os.path.join(root, ".gitignore"), "build/\n")


def copy_module(source, destination, manifest=None):
    shutil.copytree(source, destination, ignore=shutil.ignore_patterns(".git", "build"))
    make_git_module(destination)
    if manifest is not None:
        write_text(
            os.path.join(destination, "zx-package.json"),
            json.dumps(manifest, indent=2) + "\n",
        )
    return commit_all(destination, "fixture module")


def make_meshy_module(root):
    os.makedirs(root)
    make_git_module(root)
    write_text(
        os.path.join(root, "zx-package.json"),
        json.dumps(MESHY_MANIFEST, indent=2) + "\n",
    )
    write_text(os.path.join(root, "service.json"), json.dumps(SERVICE_JSON, indent=2) + "\n")
    write_text(os.path.join(root, "native.c"), NATIVE_C)
    write_text(os.path.join(root, "notes.md"), NOTES_MD)
    return commit_all(root, "fixture host-only module")


def bump_revision(root, filename, message):
    with open(os.path.join(root, filename), "a", encoding="utf-8") as handle:
        handle.write("\n// %s\n" % message)
    return commit_all(root, message)


def zxpm(*arguments, expect_fail=False):
    """Run one real zxpm command in-process against the mock registry."""
    stdout_io, stderr_io = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(stdout_io), contextlib.redirect_stderr(stderr_io):
        code = zxpm_module.main(list(arguments))
    stdout, stderr = stdout_io.getvalue(), stderr_io.getvalue()
    if expect_fail:
        check(code != 0, "zxpm %s unexpectedly succeeded" % arguments[0])
    else:
        check(
            code == 0,
            "zxpm %s failed: %s" % (arguments[0], stderr.strip() or stdout.strip()),
        )
    return stdout, stderr


def load_json(path):
    with open(path, "r", encoding="utf-8") as handle:
        return json.load(handle)


def tree_snapshot(base):
    snapshot = {}
    for directory, _, files in os.walk(base):
        for filename in files:
            path = os.path.join(directory, filename)
            with open(path, "rb") as handle:
                snapshot[os.path.relpath(path, base)] = hashlib.sha256(
                    handle.read()
                ).hexdigest()
    return snapshot


def check_compiler_inputs(workspace):
    root = os.path.join(workspace, "compiler")
    child = os.path.join(root, "modules", "codec")
    os.makedirs(child)
    make_git_module(root)
    make_git_module(child)
    header = os.path.join(child, "codec.h")
    write_text(header, "#define VERSION 1\n")
    pinned = commit_all(child, "initial header")
    write_text(os.path.join(root, "main.c"), '#include "modules/codec/codec.h"\n')
    commit_all(root, "pin compiler inputs")
    inputs = {"main.c", "modules/codec/codec.h"}

    def dirty(*extra):
        return zxpm_module.compiler_inputs_dirty(root, inputs.union(extra))

    check(not dirty(), "a clean pinned header must be publishable")
    os.makedirs(os.path.join(child, "build"))
    write_text(os.path.join(child, "build", "ignored.h"), "/* local */\n")
    check(dirty("modules/codec/build/ignored.h"), "reject ignored submodule inputs")
    check(dirty("modules/unknown.h"), "reject untracked inputs next to a gitlink")
    write_text(header, "#define VERSION 2\n")
    check(dirty(), "reject edited headers inside a gitlink")
    git(child, "add", "codec.h")
    check(dirty(), "reject staged headers inside a gitlink")
    commit_all(child, "new header")
    check(dirty(), "reject a clean checkout at a different commit")
    git(root, "add", "modules/codec")
    git(child, "checkout", "-q", pinned)
    check(dirty(), "reject a changed index gitlink even with the pinned checkout")


def check_credentials(workspace):
    """The owner credential order: explicit token, env, then the file."""
    config_home = os.path.join(workspace, "config")
    token_path = os.path.join(config_home, "ziran", "package-token")
    os.makedirs(os.path.dirname(token_path))
    saved = {key: os.environ.get(key) for key in ("XDG_CONFIG_HOME", "ZIRAN_GITEA_TOKEN")}

    def restore():
        for key, value in saved.items():
            if value is None:
                os.environ.pop(key, None)
            else:
                os.environ[key] = value

    try:
        os.environ.pop("ZIRAN_GITEA_TOKEN", None)
        os.environ["XDG_CONFIG_HOME"] = config_home
        check(pkg_registry.Registry().token is None, "a missing token file means no token")
        write_text(token_path, "file-token\n")
        check(
            pkg_registry.Registry().token == "file-token",
            "the configured token file must be read and trimmed",
        )
        os.environ["ZIRAN_GITEA_TOKEN"] = "env-token"
        check(
            pkg_registry.Registry().token == "env-token",
            "ZIRAN_GITEA_TOKEN must win over the token file",
        )
        check(
            pkg_registry.Registry(token="explicit").token == "explicit",
            "an explicit token must win over everything",
        )
        os.environ.pop("ZIRAN_GITEA_TOKEN", None)
        os.remove(token_path)
        os.mkdir(token_path)  # a directory can never be read as token text
        try:
            pkg_registry.Registry()
            fail("an unreadable token file must be a hard error")
        except pkg_registry.RegistryError:
            pass
    finally:
        restore()


def check_image_feature_bits(directory):
    """Test the header predicate separately from parsing optional table bodies."""
    image = os.path.join(directory, "features.zx")
    for revision in (1, 2):
        for flags in (*range(64), 71, 0x80000007, 0xffffffff):
            with open(image, "wb") as handle:
                handle.write(struct.pack("<4sIII", b"ZX01", revision, 16, flags))
            try:
                zxpm_module.check_image_header(BYTES_MANIFEST, image)
                accepted = True
            except zxpm_module.CommandError:
                accepted = False
            check(accepted == (flags in (7, 23, 39, 55)),
                  f"unexpected header verdict for revision {revision}, features {flags:#x}")


def check_image_headers(directory):
    """Even a matching hash and an omitted imageFormat cannot authorize other headers."""
    path = os.path.join(directory, "manifest.json")
    image = os.path.join(directory, "array.zx")
    with open(path, encoding="utf-8") as handle:
        original = handle.read()
    with open(image, "rb") as handle:
        data = handle.read()
    staged = json.loads(original)
    del staged["imageFormat"]
    try:
        write_text(path, json.dumps(staged))
        zxpm("verify", "--staged", directory, "--ziran", ZIRAN)
        invalid_headers = [b"ZX03" + data[4:], data[:4] + (3).to_bytes(4, "little") + data[8:],
                           data[:-1], data[:4]]
        invalid_headers.extend(data[:12] + features.to_bytes(4, "little") + data[16:]
                               for features in (*range(7), 8, 15, 0xffffffff))
        for invalid in invalid_headers:
            with open(image, "wb") as handle:
                handle.write(invalid)
            staged["entries"]["array"]["sha256"] = hashlib.sha256(invalid).hexdigest()
            write_text(path, json.dumps(staged))
            _, stderr = zxpm("verify", "--staged", directory, "--ziran", ZIRAN, expect_fail=True)
            check("invalid ZX01 image header" in stderr, "reject invalid staged header: " + stderr)
    finally:
        with open(image, "wb") as handle:
            handle.write(data)
        write_text(path, original)


def run_fixture(workspace, registry):
    modules_root = os.path.join(workspace, "sdk", "modules")
    os.makedirs(modules_root)
    bytes_root = os.path.join(modules_root, "bytes")
    text_root = os.path.join(modules_root, "text")
    meshy_root = os.path.join(modules_root, "meshy-module")
    update_root = os.path.join(workspace, "sdk")
    sdk = os.path.join(workspace, "sdk")
    lock_path = os.path.join(update_root, "ziran-packages.lock")

    bytes_commit = copy_module(
        os.path.join(REAL_MODULES, "bytes"), bytes_root, manifest=BYTES_MANIFEST
    )
    text_commit = copy_module(
        os.path.join(REAL_MODULES, "text"), text_root, manifest=TEXT_MANIFEST
    )
    meshy_commit = make_meshy_module(meshy_root)
    # Publications stage and install under the build-qualified version.
    sdk_head = git(SDK_ROOT, "rev-parse", "HEAD")

    def build_id(commit):
        return commit + "+" + sdk_head

    def staged_dir(root):
        return os.path.join(root, "build", "packages")

    def update_args(*extra):
        return [
            "update",
            "--root",
            update_root,
            "--sdk",
            sdk,
            "--ziran",
            ZIRAN,
            *extra,
        ]

    # Peers resolve from the sibling checkouts without any registry call.
    peers = json.loads(zxpm("peers", "--root", text_root)[0])
    peer = next((item for item in peers if item["name"] == "ziran/bytes"), None)
    check(peer is not None, "peers must resolve the bytes dependency")
    check(peer["commit"] == bytes_commit, "peers must use the sibling bytes commit")
    check(peer["source"] == "sibling:bytes", "peers must record the sibling source")
    check(peer["dir"] == "bytes", "the bytes directory alias is bytes")

    # A clean module can still compile from uncommitted sibling sources.
    peer_source = os.path.join(bytes_root, "array.ts")
    with open(peer_source, "rb") as handle:
        original = handle.read()
    with open(peer_source, "ab") as handle:
        handle.write(b"\n// An uncommitted peer edit.\n")
    zxpm("build", "--root", text_root, "--ziran", ZIRAN)
    with open(peer_source, "wb") as handle:
        handle.write(original)
    _, stderr = zxpm("publish", "--root", text_root, expect_fail=True)
    check("dirty sources" in stderr, "persist the dirty peer rejection in staging")
    check(registry.latest("ziran", "text") is None, "a dirty peer must never move latest")

    # A package revision cannot silently change its promised binary format.
    descriptor = os.path.join(bytes_root, "zx-package.json")
    for tag in ("ZX1", "ZX02", "ZX03", "ZX04", "ZX05"):
        write_text(descriptor, json.dumps(dict(BYTES_MANIFEST, imageFormat=tag)) + "\n")
        _, stderr = zxpm("build", "--root", bytes_root, "--ziran", ZIRAN, expect_fail=True)
        check("must be ZX01" in stderr, "reject malformed or incompatible imageFormat: " + stderr)
    write_text(descriptor, json.dumps(BYTES_MANIFEST, indent=2) + "\n")

    # Real builds with the current checkout's ./ziran.
    zxpm("build", "--root", bytes_root, "--ziran", ZIRAN)
    zxpm("build", "--root", text_root, "--ziran", ZIRAN)
    zxpm("build", "--root", meshy_root, "--ziran", ZIRAN)

    # A valid hash alone cannot make a mismatched format promise true.
    directory = staged_dir(bytes_root)
    check_image_headers(directory)
    path = os.path.join(directory, "manifest.json")
    with open(path, encoding="utf-8") as handle:
        staged_text = handle.read()
    write_text(path, json.dumps(dict(json.loads(staged_text), imageFormat="ZX02")))
    _, stderr = zxpm("verify", "--staged", directory, "--ziran", ZIRAN, expect_fail=True)
    check("must be ZX01" in stderr, "reject incompatible staged imageFormat: " + stderr)
    _, stderr = zxpm("publish", "--root", bytes_root, expect_fail=True)
    check("staged imageFormat differs" in stderr, "check the committed package tag before upload")
    check(not registry.generic, "invalid stages must not upload any files")
    write_text(path, staged_text)

    # Publishing uploads every file, verifies them, then moves the pointer.
    zxpm("publish", "--root", bytes_root)
    zxpm("publish", "--root", text_root)
    zxpm("publish", "--root", meshy_root)
    check(json.loads(registry.latest("ziran", "bytes"))["imageFormat"] == "ZX01",
          "preserve imageFormat in the immutable manifest")
    manifest_one = registry.latest("ziran", "text")
    check(manifest_one is not None, "publish must write the latest pointer")
    published = json.loads(manifest_one.decode("utf-8"))
    check(published["commit"] == text_commit, "the pointer must name the built commit")
    check(published["dirty"] is False, "a clean tree must publish a clean manifest")
    check(
        registry.get("ziran", "text", build_id(text_commit), "utf8.zx") is not None,
        "entry images are stored under the build-qualified version",
    )
    check(
        registry.latest("ziran", "meshy-module") is not None,
        "host-only packages publish a pointer too",
    )

    # Update installs the transitive closure and locks exact revisions.
    zxpm(*update_args("--name", "ziran/text", "--name", "ziran/meshy-module"))
    lock = load_json(lock_path)
    check(
        set(lock["packages"]) == {"ziran/text", "ziran/bytes", "ziran/meshy-module"},
        "update must install the transitive closure once",
    )
    check(
        lock["packages"]["ziran/meshy-module"]["dir"] == "meshy",
        "the lock alias strips the -module suffix",
    )
    check(
        lock["packages"]["ziran/text"]["commit"] == text_commit,
        "the lock records the installed commit",
    )
    check(
        os.path.isfile(os.path.join(sdk, "ziran", "text", "utf8.zx")),
        "entry images install into the SDK cache",
    )
    check(
        os.path.isfile(os.path.join(sdk, "ziran", "bytes", "array.zx")),
        "transitive dependencies install into the SDK cache",
    )
    check(
        os.path.isfile(
            os.path.join(sdk, "ziran", "meshy-module", "service.json")
        ),
        "host files install at their repository-relative paths",
    )

    # A locked update reuses everything and rewrites an identical lock.
    lock_bytes = open(lock_path, "rb").read()
    stdout, _ = zxpm(*update_args("--name", "ziran/text", "--name", "ziran/meshy-module"))
    check("already present" in stdout, "a locked update must reuse installed trees")
    check(
        open(lock_path, "rb").read() == lock_bytes,
        "a locked update must not change the lock",
    )

    # verify re-checks an installed tree against its manifest.
    zxpm(
        "verify",
        "--directory",
        os.path.join(sdk, "ziran", "text"),
        "--ziran",
        ZIRAN,
    )

    # A new revision is ignored while locked, and --latest moves deliberately.
    text_commit_two = bump_revision(text_root, "concat.c", "revision two")
    bytes_commit_two = bump_revision(bytes_root, "array.ts", "revision two")
    zxpm("build", "--root", bytes_root, "--ziran", ZIRAN)
    zxpm("build", "--root", text_root, "--ziran", ZIRAN)

    def staged(root, commit):
        return root, staged_dir(root)

    revision_two = ("publish-group", "--package", *staged(bytes_root, bytes_commit_two),
                    "--package", *staged(text_root, text_commit_two))
    generation_one = registry.index_key("ziran")
    _, stderr = zxpm(*revision_two[:4], expect_fail=True)
    check("ziran/text requires ziran/bytes" in stderr, "group must detect a stale reverse peer")
    check(registry.get("ziran", "bytes", bytes_commit_two, "manifest.json") is None,
          "a partial group must fail before uploading")
    zxpm(*revision_two, "--dry-run")
    check(registry.index_key("ziran") == generation_one, "a group dry run must leave latest unchanged")
    zxpm(*revision_two)
    generation_two = registry.index_key("ziran")
    check(int(generation_two[2]) == int(generation_one[2]) + 1,
          "both updates must use one generation")
    manifest_two = registry.latest("ziran", "text")
    check(
        json.loads(manifest_two.decode("utf-8"))["commit"] == text_commit_two,
        "revision two must publish",
    )
    zxpm(*update_args("--name", "ziran/text", "--name", "ziran/meshy-module"))
    lock = load_json(lock_path)
    check(
        lock["packages"]["ziran/text"]["commit"] == text_commit,
        "a locked update must ignore the newer revision",
    )
    zxpm(*update_args("--name", "ziran/text", "--name", "ziran/meshy-module", "--latest"))
    lock = load_json(lock_path)
    check(
        lock["packages"]["ziran/text"]["commit"] == text_commit_two,
        "--latest must move the locked package to the new revision",
    )

    # Tampered and truncated registry bytes fail before anything installs.
    lock_bytes = open(lock_path, "rb").read()
    baseline = tree_snapshot(sdk)
    image_key = ("ziran", "text", build_id(text_commit_two), "utf8.zx")
    original_image = registry.get(*image_key)
    check(original_image is not None, "the fixture image must be stored")
    tampered = bytearray(original_image)
    tampered[0] = tampered[0] ^ 0xFF
    registry.generic[image_key] = bytes(tampered)
    _, stderr = zxpm(*update_args("--name", "ziran/text", "--latest"), expect_fail=True)
    check("mismatch" in stderr, "tampered bytes must fail with a hash mismatch")
    check(open(lock_path, "rb").read() == lock_bytes, "a failed update must not touch the lock")
    check(tree_snapshot(sdk) == baseline, "a failed update must not install anything")
    registry.generic[image_key] = original_image[:-8]
    _, stderr = zxpm(*update_args("--name", "ziran/text", "--latest"), expect_fail=True)
    check("mismatch" in stderr, "truncated bytes must fail with a hash mismatch")
    check(open(lock_path, "rb").read() == lock_bytes, "a failed update must not touch the lock")
    check(tree_snapshot(sdk) == baseline, "a failed update must not install anything")
    registry.generic[image_key] = original_image

    # A poisoned latest pointer fails cleanly and the lock stays intact.
    key = registry.index_key("ziran")
    original_index = registry.generic[key]
    poison = json.loads(original_index)
    poison["packages"]["text"]["manifest_sha256"] = "f" * 64
    registry.generic[key] = json.dumps(poison).encode()
    _, stderr = zxpm(*update_args("--name", "ziran/text", "--latest"), expect_fail=True)
    check("latest manifest hash mismatch" in stderr, "a poisoned index must fail manifest verification")
    check(open(lock_path, "rb").read() == lock_bytes, "a failed update must not touch the lock")
    check(tree_snapshot(sdk) == baseline, "a failed update must not install anything")
    registry.generic[key] = original_index

    # A concurrent publication conflict fails without moving the pointer.
    text_commit_three = bump_revision(text_root, "utf8.c", "revision three")
    bytes_commit_three = bump_revision(bytes_root, "array.ts", "revision three")
    zxpm("build", "--root", bytes_root, "--ziran", ZIRAN)
    zxpm("build", "--root", text_root, "--ziran", ZIRAN)
    revision_three = ("publish-group", "--package", *staged(bytes_root, bytes_commit_three),
                      "--package", *staged(text_root, text_commit_three))
    registry.conflict_index = True
    _, stderr = zxpm(*revision_three, expect_fail=True)
    check(
        "HTTP 409" in stderr,
        "an unexplained index conflict must fail without retrying another generation",
    )
    check(
        registry.latest("ziran", "text") == manifest_two,
        "a failed publication must leave the previous pointer in place",
    )
    zxpm(*update_args("--name", "ziran/text", "--name", "ziran/meshy-module"))
    check(
        load_json(lock_path)["packages"]["ziran/text"]["commit"] == text_commit_two,
        "the locked update still works after a failed publication",
    )
    registry.conflict_index = False
    stdout, _ = zxpm(*revision_three)
    check("verified" in stdout, "a retry must verify the already-stored bytes")
    check("2 latest entries moved" in stdout, "the retry must move both pointers")
    zxpm(*update_args("--name", "ziran/text", "--name", "ziran/meshy-module", "--latest"))
    check(
        load_json(lock_path)["packages"]["ziran/text"]["commit"] == text_commit_three,
        "--latest must reach revision three after the retry",
    )
    stdout, _ = zxpm(*revision_three)
    check("verified" in stdout, "an identical republication verifies every file")
    check("0 latest entries moved" in stdout, "identical republication leaves latest intact")

    # A new toolchain publishes a new immutable build of the same version.
    saved_repository_commit = zxpm_module.repository_commit
    fake_toolchain = {"commit": None}

    def with_fake_toolchain(root):
        commit = saved_repository_commit(root)
        if os.path.realpath(root) == os.path.realpath(SDK_ROOT):
            return fake_toolchain["commit"] or commit
        return commit

    try:
        zxpm_module.repository_commit = with_fake_toolchain
        toolchain_one = "a1" * 20
        toolchain_two = "b2" * 20
        fake_toolchain["commit"] = toolchain_one
        zxpm("build", "--root", text_root, "--ziran", ZIRAN)
        build_one = staged_dir(text_root)
        zxpm("publish", "--root", text_root, "--out", build_one)
        check(
            registry.get("ziran", "text",
                         text_commit_three + "+" + toolchain_one, "manifest.json") is not None,
            "a new toolchain publishes a new immutable build of the same version",
        )
        check(
            registry.get("ziran", "text",
                         text_commit_three + "+" + sdk_head, "manifest.json") is not None,
            "the previous build stays downloadable",
        )
        row = json.loads(registry.generic[registry.index_key("ziran")])["packages"]["text"]
        check(row["build"] == toolchain_one and row["commit"] == text_commit_three,
              "the latest row names the new build")
        zxpm(*update_args("--name", "ziran/text", "--latest"))
        lock = load_json(lock_path)
        check(lock["packages"]["ziran/text"]["build"] == toolchain_one,
              "the lock pins the installed build")
        check(os.path.isfile(
            os.path.join(sdk, "ziran", "text", "utf8.zx")
        ), "a new build takes the place of the installed one")

        # The same build republishes as verified bytes, never a second copy.
        stdout, _ = zxpm("publish", "--root", text_root, "--out", build_one)
        check("verified" in stdout, "an identical build republication verifies")
        manifest_path = os.path.join(build_one, "manifest.json")
        staged_bytes = open(manifest_path, "rb").read()
        write_text(manifest_path, json.dumps(
            dict(json.loads(staged_bytes), description="tampered")) + "\n")
        _, stderr = zxpm("publish", "--root", text_root, "--out", build_one, expect_fail=True)
        check("already holds different bytes" in stderr,
              "one build is immutable, whatever restaged: " + stderr)
        write_text(manifest_path, staged_bytes.decode("utf-8"))

        # A second build of the same version moves latest again.
        fake_toolchain["commit"] = toolchain_two
        zxpm("build", "--root", text_root, "--ziran", ZIRAN)
        zxpm("publish", "--root", text_root, "--out",
             staged_dir(text_root))
        row = json.loads(registry.generic[registry.index_key("ziran")])["packages"]["text"]
        check(row["build"] == toolchain_two, "the pointer follows the newer build")

        # A qualified pin resolves through the registry at the exact build.
        pinner_commit = copy_module(
            os.path.join(REAL_MODULES, "bytes"),
            os.path.join(modules_root, "pinner"),
            manifest={
                "format": 1,
                "name": "ziran/pinner",
                "entries": {"array": {"source": "array.ts", "kind": "library"}},
                "dependencies": {"ziran/text": text_commit_three + "+" + toolchain_one},
            },
        )
        zxpm("build", "--root", os.path.join(modules_root, "pinner"), "--ziran", ZIRAN)
        peers = json.loads(zxpm("peers", "--root", os.path.join(modules_root, "pinner"))[0])
        peer = next(item for item in peers if item["name"] == "ziran/text")
        check(peer["commit"] == text_commit_three and peer["build"] == toolchain_one,
              "a qualified pin resolves the exact build")
        staged = json.loads(open(os.path.join(
            staged_dir(os.path.join(modules_root, "pinner")),
            "manifest.json"), encoding="utf-8").read())
        check(staged["dependencies"]["ziran/text"]["build"] == toolchain_one,
              "the staged manifest pins the peer build")
        descriptor = os.path.join(modules_root, "pinner", "zx-package.json")
        write_text(descriptor, json.dumps(dict(
            json.loads(open(descriptor, encoding="utf-8").read()),
            dependencies={"ziran/text": text_commit_three + "+" + "c3" * 20},
        ), indent=2) + "\n")
        commit_all(os.path.join(modules_root, "pinner"), "pin a missing build")
        _, stderr = zxpm("build", "--root", os.path.join(modules_root, "pinner"),
                         "--ziran", ZIRAN, expect_fail=True)
        check("no manifest published" in stderr,
              "a pin to an unpublished build fails: " + stderr)
    finally:
        zxpm_module.repository_commit = saved_repository_commit


def main():
    # Independent candidate workflows supply their own checkout at MODULE_DIR.
    # Resolve its peers without moving the candidate to the SDK's revision.
    if os.environ.get("CORE_REPO") == "ziran/ziran" and os.environ.get("MODULE_DIR"):
        from sdk_modules import BOOTSTRAP, install
        candidate = os.environ["MODULE_DIR"]
        root = Path(SDK_ROOT)
        manifest = json.loads((root / "modules" / candidate / "zx-package.json").read_text())
        peers = {name.removeprefix("ziran/") for name in manifest.get("dependencies", {})}
        install(root, set(BOOTSTRAP) | peers, candidate=candidate)
    check(
        os.path.isfile(ZIRAN) and os.access(ZIRAN, os.X_OK),
        "missing executable %s" % ZIRAN,
    )
    for module in ("bytes", "text"):
        check(
            os.path.isfile(os.path.join(REAL_MODULES, module, "zx-package.json")),
            "missing fixture source module %s" % module,
        )
    workspace = tempfile.mkdtemp(prefix="zxpm-e2e-")
    registry = LocalRegistry()
    original_urlopen = urllib.request.urlopen
    urllib.request.urlopen = registry.urlopen
    try:
        check_image_feature_bits(workspace)
        check_compiler_inputs(workspace)
        check_credentials(workspace)
        run_fixture(workspace, registry)
    finally:
        urllib.request.urlopen = original_urlopen
        shutil.rmtree(workspace, ignore_errors=True)
    print("e2e: all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
