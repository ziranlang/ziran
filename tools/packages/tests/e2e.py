#!/usr/bin/env python3
"""End-to-end fixture for the Tao ZX package tooling.

The fixture runs the real zxpm commands in-process against a mock Gitea
registry that mirrors the two server behaviors zxpm depends on:
commit-addressed generic files refuse a repeated filename (HTTP 409),
and the latest pointer is latest.json on the repository's zx-packages
branch, written through the contents API under a blob sha precondition.

It builds real modules with the current checkout's ./ziran launcher and
proves the happy paths (peer resolution, build, publish, transitive
update, locking, verification, deliberate latest refresh) and every
failure path: tampered bytes, truncated downloads, a poisoned latest
pointer and a concurrently moved latest pointer must fail without
installing anything or disturbing a valid lock.
"""

import base64
import contextlib
import hashlib
import io
import json
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
from email.message import Message

TOOLS = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TAO_ROOT = os.path.dirname(os.path.dirname(TOOLS))
ZIRAN = os.path.join(TAO_ROOT, "ziran")
REAL_MODULES = os.path.join(TAO_ROOT, "modules")

sys.dont_write_bytecode = True
sys.path.insert(0, TOOLS)

import registry as pkg_registry  # noqa: E402
import zxpm as zxpm_module  # noqa: E402


BYTES_MANIFEST = {
    "format": 1,
    "name": "ziran/bytes",
    "description": "Generic Tao bytes module for the package fixture.",
    "entries": {"array": {"source": "array.ts", "kind": "library"}},
}

TEXT_MANIFEST = {
    "format": 1,
    "name": "ziran/text",
    "description": "Generic Tao text module for portable ZX applications.",
    "entries": {
        "utf8": {"source": "utf8.ts", "kind": "library"},
        "concat": {"source": "concat.ts", "kind": "library"},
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
    """In-process Gitea: immutable generic files plus a branch-backed pointer."""

    def __init__(self):
        self.generic = {}  # (owner, package, version, filename) -> bytes
        self.branches = {}  # (owner, repo) -> {branch: {"sha", "data"}}
        self.conflict_contents = False

    def latest(self, owner, package):
        branch = self.branches.get((owner, package), {}).get("zx-packages")
        return None if branch is None else branch["data"]

    def set_latest(self, owner, package, data, sha="fixture-sha"):
        self.branches.setdefault((owner, package), {})["zx-packages"] = {
            "sha": sha,
            "data": data,
        }

    def get(self, owner, package, version, filename):
        return self.generic.get((owner, package, version, filename))

    def handle(self, method, url, data):
        parsed = urllib.parse.urlsplit(url)
        segments = [urllib.parse.unquote(part) for part in parsed.path.split("/") if part]
        query = urllib.parse.parse_qs(parsed.query)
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
                if key in self.generic:
                    return 409, b""  # immutable: repeated filenames are refused
                self.generic[key] = data
                return 201, b""
            return 405, b""
        if segments[:3] == ["api", "v1", "repos"] and len(segments) >= 6:
            owner, repo = segments[3], segments[4]
            if len(segments) == 6 and segments[5] == "branches" and method == "POST":
                payload = json.loads(data.decode("utf-8"))
                name = payload.get("new_branch_name")
                store = self.branches.setdefault((owner, repo), {})
                if name in store:
                    return 409, b""  # the branch already exists
                store[name] = {"sha": "base", "data": None}
                return 201, json.dumps({"name": name}).encode("utf-8")
            if len(segments) == 7 and segments[5] == "branches" and method == "GET":
                if segments[6] in self.branches.get((owner, repo), {}):
                    return 200, json.dumps({"name": segments[6]}).encode("utf-8")
                return 404, b""
            if len(segments) == 7 and segments[5] == "contents":
                ref = (query.get("ref") or [None])[0]
                store = self.branches.setdefault((owner, repo), {})
                branch = store.get(ref)
                if method == "GET":
                    if branch is None or branch["data"] is None:
                        return 404, b""
                    record = {
                        "type": "file",
                        "content": base64.b64encode(branch["data"]).decode("ascii"),
                        "sha": branch["sha"],
                    }
                    return 200, json.dumps(record).encode("utf-8")
                if method == "PUT":
                    if self.conflict_contents:
                        return 422, b""  # the live API rejects a stale sha with 422
                    try:
                        payload = json.loads(data.decode("utf-8"))
                    except ValueError:
                        return 400, b""
                    ref = payload.get("branch") or ref
                    branch = store.get(ref)
                    written = base64.b64decode(payload.get("content", ""))
                    if branch is None or branch["data"] is None:
                        if payload.get("sha") is not None:
                            return 422, b""  # cannot update a nonexistent file
                    elif payload.get("sha") != branch["sha"]:
                        return 422, b""
                    new_sha = "sha-" + hashlib.sha256(written).hexdigest()
                    store[ref] = {"sha": new_sha, "data": written}
                    record = {
                        "type": "file",
                        "content": payload["content"],
                        "sha": new_sha,
                    }
                    return 200, json.dumps(record).encode("utf-8")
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


def run_fixture(workspace, registry):
    modules_root = os.path.join(workspace, "tao", "modules")
    os.makedirs(modules_root)
    bytes_root = os.path.join(modules_root, "bytes")
    text_root = os.path.join(modules_root, "text")
    meshy_root = os.path.join(modules_root, "meshy-module")
    update_root = os.path.join(workspace, "tao")
    sdk = os.path.join(workspace, "sdk")
    lock_path = os.path.join(update_root, "ziran-packages.lock")

    bytes_commit = copy_module(
        os.path.join(REAL_MODULES, "bytes"), bytes_root, manifest=BYTES_MANIFEST
    )
    text_commit = copy_module(
        os.path.join(REAL_MODULES, "text"), text_root, manifest=TEXT_MANIFEST
    )
    meshy_commit = make_meshy_module(meshy_root)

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

    # Real builds with the current checkout's ./ziran.
    zxpm("build", "--root", bytes_root, "--ziran", ZIRAN)
    zxpm("build", "--root", text_root, "--ziran", ZIRAN)
    zxpm("build", "--root", meshy_root, "--ziran", ZIRAN)

    # Publishing uploads every file, verifies them, then moves the pointer.
    zxpm("publish", "--root", bytes_root)
    zxpm("publish", "--root", text_root)
    zxpm("publish", "--root", meshy_root)
    manifest_one = registry.latest("ziran", "text")
    check(manifest_one is not None, "publish must write the latest pointer")
    published = json.loads(manifest_one.decode("utf-8"))
    check(published["commit"] == text_commit, "the pointer must name the built commit")
    check(published["dirty"] is False, "a clean tree must publish a clean manifest")
    check(
        registry.get("ziran", "text", text_commit, "utf8.zx") is not None,
        "entry images are stored under the full commit",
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
        os.path.isfile(os.path.join(sdk, "ziran", "text", text_commit, "utf8.zx")),
        "entry images install into the SDK cache",
    )
    check(
        os.path.isfile(os.path.join(sdk, "ziran", "bytes", bytes_commit, "array.zx")),
        "transitive dependencies install into the SDK cache",
    )
    check(
        os.path.isfile(
            os.path.join(sdk, "ziran", "meshy-module", meshy_commit, "service.json")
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
        os.path.join(sdk, "ziran", "text", text_commit),
        "--ziran",
        ZIRAN,
    )

    # A new revision is ignored while locked, and --latest moves deliberately.
    text_commit_two = bump_revision(text_root, "concat.ts", "revision two")
    bytes_commit_two = bump_revision(bytes_root, "array.ts", "revision two")
    zxpm("build", "--root", bytes_root, "--ziran", ZIRAN)
    zxpm("build", "--root", text_root, "--ziran", ZIRAN)
    zxpm("publish", "--root", bytes_root)
    zxpm("publish", "--root", text_root)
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
    image_key = ("ziran", "text", text_commit_two, "utf8.zx")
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
    poison = json.loads(manifest_two.decode("utf-8"))
    poison["commit"] = "f" * 40
    registry.set_latest(
        "ziran",
        "text",
        (json.dumps(poison, sort_keys=True, indent=2) + "\n").encode("utf-8"),
    )
    _, stderr = zxpm(*update_args("--name", "ziran/text", "--latest"), expect_fail=True)
    check(
        "registry lacks" in stderr,
        "a poisoned pointer must fail while fetching its files",
    )
    check(open(lock_path, "rb").read() == lock_bytes, "a failed update must not touch the lock")
    check(tree_snapshot(sdk) == baseline, "a failed update must not install anything")
    registry.set_latest("ziran", "text", manifest_two)

    # A concurrent publication conflict fails without moving the pointer.
    text_commit_three = bump_revision(text_root, "utf8.ts", "revision three")
    bytes_commit_three = bump_revision(bytes_root, "array.ts", "revision three")
    zxpm("build", "--root", bytes_root, "--ziran", ZIRAN)
    zxpm("build", "--root", text_root, "--ziran", ZIRAN)
    registry.conflict_contents = True
    _, stderr = zxpm("publish", "--root", text_root, expect_fail=True)
    check(
        "concurrent" in stderr,
        "a lost pointer race must fail as a concurrent publication",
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
    registry.conflict_contents = False
    stdout, _ = zxpm("publish", "--root", text_root)
    check("verified" in stdout, "a retry must verify the already-stored bytes")
    check("published latest" in stdout, "the retry must move the pointer")
    zxpm("publish", "--root", bytes_root)
    zxpm(*update_args("--name", "ziran/text", "--name", "ziran/meshy-module", "--latest"))
    check(
        load_json(lock_path)["packages"]["ziran/text"]["commit"] == text_commit_three,
        "--latest must reach revision three after the retry",
    )
    stdout, _ = zxpm("publish", "--root", text_root)
    check("verified" in stdout, "an identical republication verifies every file")
    check("latest already points" in stdout, "identical republication leaves latest intact")


def main():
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
        check_credentials(workspace)
        run_fixture(workspace, registry)
    finally:
        urllib.request.urlopen = original_urlopen
        shutil.rmtree(workspace, ignore_errors=True)
    print("e2e: all checks passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
