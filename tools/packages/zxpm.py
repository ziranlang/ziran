#!/usr/bin/env python3
"""zxpm - build, publish and update Ziran ZX packages.

Every generic module repository carries a zx-package.json manifest and uses
this tool for its whole lifecycle:

  zxpm build    build every public TS/TSX entry image with the current
                ./ziran compiler and stage immutable commit-addressed
                artifacts plus a sha256 manifest under build/packages/
  zxpm publish  upload the staged artifacts to the Gitea generic registry
                under the build-qualified version (<commit>+<toolchain>),
                then move the latest pointer only after every uploaded
                byte has been verified
  zxpm publish-group
                verify connected versions and move one owner's index once
  zxpm update   fetch the latest published manifest, validate every hash and
                the public API of each image, install the package atomically
                into the SDK cache and record the exact resolution in a lock
                file for reproducible installs
  zxpm verify   re-check an installed package tree or a staged build
  zxpm peers    resolve peer dependencies to exact commits (used by CI)

See tools/packages/README.md for the full workflow.
"""

import argparse
import hashlib
import json
import os
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tarfile
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import manifest as pkg_manifest
import registry as pkg_registry


CORE_REPOSITORY = "ziran/ziran"
# Previously published manifests keep their original, hashed provenance.
CORE_HISTORY_ORIGINS = (CORE_REPOSITORY, "ziran/tao")
MANIFEST_NAME = "manifest.json"
BUNDLE_NAME = "bundle.tar"
DEFAULT_LOCK = "ziran-packages.lock"
TOOLCHAIN_SOURCES = (
    "GNUmakefile", "makefile", "Makefile", "ziran", "src", "types",
    "tools/native-env", "tools/compiler-cache.py", "tools/packages",
)


class CommandError(Exception):
    """A command failed; the message is safe to show directly."""


# ---- process helpers ----------------------------------------------------


def run(arguments, cwd=None):
    result = subprocess.run(
        arguments, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE
    )
    if result.returncode != 0:
        detail = result.stderr.decode("utf-8", "replace").strip()
        if not detail:
            detail = result.stdout.decode("utf-8", "replace").strip()
        raise CommandError(
            "%s failed (exit %d): %s"
            % (" ".join(arguments[:2]), result.returncode, detail)
        )
    return result.stdout.decode("utf-8", "replace")


def git(root, *arguments):
    return run(["git", "-C", root] + list(arguments)).strip()


def repository_commit(root):
    try:
        return git(root, "rev-parse", "HEAD")
    except CommandError:
        raise CommandError("%s is not inside a Git repository" % root)


def repository_dirty(root):
    """Whether tracked or untracked files under the package differ from HEAD."""
    status = git(root, "status", "--porcelain", "--untracked-files=normal", "--", ".")
    return bool(status)


def compiler_inputs(root):
    root = os.path.realpath(root)
    dependencies = run(
        ["make", "-s", "--no-print-directory", "ziran-compiler-inputs"], cwd=root,
    )
    paths = set()
    for rule in dependencies.replace("\\\n", " ").splitlines():
        target, separator, files = rule.partition(":")
        if target != "ziran-compile" or not separator:
            raise CommandError("cannot read Ziran compiler input list")
        words = shlex.shlex(files, posix=True)
        words.quotes = ""
        words.commenters = ""
        words.whitespace_split = True
        for word in words:
            path = os.path.join(root, word.replace("$$", "$"))
            for location in (path, os.path.realpath(path)):
                relative = os.path.relpath(location, root)
                if relative == ".." or relative.startswith("../"):
                    raise CommandError(
                        "Ziran compiler input is outside its checkout: %s" % word
                    )
                paths.add(relative)
    if not paths:
        raise CommandError("Ziran compiler input list is empty")
    return paths


def toolchain_source_dirty(root, inputs=None):
    """Whether the compiler's sources differ from HEAD. INPUTS saves listing them with Make."""
    status = git(
        root, "status", "--porcelain", "-z", "--ignore-submodules=all",
        "--untracked-files=all", "--", *TOOLCHAIN_SOURCES,
    )
    for record in status.split("\0"):
        # Keep published runtime providers under the usual source check. New
        # compiler files are inputs only once Make or an include selects them.
        uncompiled_candidate = (record.startswith("?? src/compiler/")
                                and not record.startswith("?? src/compiler/frontends/lua/"))
        if record and not uncompiled_candidate:
            return True
    return compiler_inputs_dirty(root, inputs or compiler_inputs(root))


def compiler_inputs_dirty(root, inputs):
    """Check inputs in their owning repositories, following only pinned gitlinks."""
    names = sorted(inputs)
    if git(root, "--literal-pathspecs", "status", "--porcelain",
           "--untracked-files=no", "--", *names):
        return True
    tracked = git(root, "--literal-pathspecs", "ls-files", "--cached", "-z", "--", *names)
    remaining = set(names).difference(tracked.split("\0"))
    if not remaining:
        return False

    # The parent index contains the gitlink, never the files below it. Check
    # both the index and the checked-out commit against HEAD before descending.
    parents = sorted({name.split("/", 1)[0] for name in remaining})
    tree = git(root, "--literal-pathspecs", "ls-tree", "-rz", "HEAD", "--", *parents)
    for record in tree.split("\0"):
        if not record.startswith("160000 commit "):
            continue
        header, path = record.split("\t", 1)
        prefix = path + "/"
        selected = {name for name in remaining if name.startswith(prefix)}
        if not selected:
            continue
        child = os.path.join(root, path)
        if (not os.path.exists(os.path.join(child, ".git")) or os.path.islink(child)
                or repository_commit(child) != header.split()[2]
                or git(root, "--literal-pathspecs", "diff", "--cached", "--name-only",
                       "--ignore-submodules=none", "HEAD", "--", path)):
            return True
        if compiler_inputs_dirty(child, {name[len(prefix):] for name in selected}):
            return True
        remaining.difference_update(selected)
    return bool(remaining)


def dirty_sibling_dependencies(root, dependencies):
    dirty = set()
    for name, dependency in dependencies.items():
        source = dependency["source"]
        if not source.startswith("sibling:"):
            continue
        path = os.path.join(os.path.dirname(root), source.removeprefix("sibling:"))
        if repository_commit(path) != dependency["commit"]:
            raise CommandError("dependency %s changed during the build; rebuild" % name)
        if repository_dirty(path):
            dirty.add(name)
    return dirty


def find_root(start=None):
    root = os.path.abspath(start or os.getcwd())
    while True:
        if os.path.isfile(os.path.join(root, "zx-package.json")):
            return root
        parent = os.path.dirname(root)
        if parent == root:
            raise CommandError(
                "no zx-package.json found in %s or any parent directory"
                % os.path.abspath(start or os.getcwd())
            )
        root = parent


def find_ziran(explicit, root):
    """Locate the current Ziran compiler launcher.

    Resolution order: --ziran, ZIRAN_BIN, then the nearest ./ziran walking
    up from the package root.  Nothing is downloaded or substituted.
    """
    if explicit:
        path = os.path.abspath(explicit)
    elif os.environ.get("ZIRAN_BIN"):
        path = os.path.abspath(os.environ["ZIRAN_BIN"])
    else:
        path = None
        directory = root
        while True:
            candidate = os.path.join(directory, "ziran")
            if os.path.isfile(candidate) and os.access(candidate, os.X_OK):
                path = candidate
                break
            parent = os.path.dirname(directory)
            if parent == directory:
                break
            directory = parent
    if not path or not os.path.isfile(path) or not os.access(path, os.X_OK):
        raise CommandError("cannot find the ./ziran launcher; pass --ziran")
    return path


def toolchain_info(ziran_path):
    """Exact provenance of the compiler that produced the images."""
    source_root = os.path.dirname(os.path.abspath(ziran_path))
    info = {
        "repository": CORE_REPOSITORY,
        "commit": repository_commit(source_root),
        "ziran_sha256": pkg_manifest.sha256_file(ziran_path),
    }
    compiler = os.path.join(source_root, "build", "ziran-compile")
    if os.path.isfile(compiler):
        info["compiler_sha256"] = pkg_manifest.sha256_file(compiler)
    return info


def check_image_header(package, path):
    """Require the same header as zx_image_is_current, even for untagged packages."""
    with open(path, "rb") as handle:
        header = handle.read(16)
        size = os.fstat(handle.fileno()).st_size
    if len(header) != 16:
        raise CommandError("%s: invalid %s image header in %s" % (
            package["name"], pkg_manifest.IMAGE_FORMAT, os.path.basename(path)))
    magic, revision, stored, flags = struct.unpack("<4sIII", header)
    if (magic != pkg_manifest.IMAGE_FORMAT.encode("ascii")
            or revision not in pkg_manifest.IMAGE_REVISIONS
            or stored != size
            or (flags & ~pkg_manifest.IMAGE_OPTIONAL_FEATURES) != pkg_manifest.IMAGE_FEATURES):
        raise CommandError("%s: invalid %s image header in %s" % (
            package["name"], pkg_manifest.IMAGE_FORMAT, os.path.basename(path)))


def inspect_image(ziran_path, image_path):
    output = run([ziran_path, "inspect", image_path])
    try:
        api = json.loads(output)
    except ValueError as error:
        raise CommandError("inspect output is not JSON: %s" % error)
    if not isinstance(api, dict):
        raise CommandError("inspect output is not an object")
    return api


def has_runtime_code(api):
    return (
        int(api.get("functions", 0)) >= 1
        or int(api.get("entry", -1)) >= 0
        or int(api.get("view", -1)) >= 0
    )


def sibling_directories(root):
    """Checkout directories that may hold sibling module packages."""
    candidates = [os.path.dirname(root)]
    modules = os.path.join(os.path.dirname(root), "modules")
    if os.path.isdir(modules):
        candidates.insert(0, modules)
    return candidates


def sibling_staged_build(path, sibling, wanted_build=None):
    """The toolchain commit of the sibling's own staged build.

    A peer checkout that zxpm build staged records exactly which build of
    it exists; naming that build in a publication lets consumers resolve
    the peer at an immutable build-qualified version instead of hunting a
    bare commit the registry no longer publishes.  With several staged
    builds only one matching the wanted toolchain is unambiguous.
    """
    base = os.path.join(path, "build", "packages")
    prefix = sibling + "+"
    try:
        staged = [
            name[len(prefix):]
            for name in os.listdir(base)
            if name.startswith(prefix)
            and os.path.isfile(os.path.join(base, name, MANIFEST_NAME))
        ]
    except OSError:
        return None
    if wanted_build in staged:
        return wanted_build
    if len(staged) != 1:
        return None
    build = staged[0]
    if not pkg_manifest.COMMIT_RE.fullmatch(build):
        return None
    return build


def resolve_dependency(name, wanted, root, reg):
    """Resolve one peer dependency to an exact published build.

    A build-qualified pin (<commit>+<toolchain>) resolves through the
    registry and pins both the module version and the build.  A bare
    commit prefers a matching sibling checkout; a latest request resolves
    from the sibling checkout or the registry's latest manifest.  Registry
    results carry the resolved toolchain build, and a sibling result adds
    the build its own staging names, so consumers never depend on bare
    manifests the registry stopped publishing.
    """
    if wanted != "latest":
        commit, build = pkg_manifest.split_version(wanted)
        if build is None:
            for directory in sibling_directories(root):
                if not os.path.isdir(directory):
                    continue
                for entry in sorted(os.listdir(directory)):
                    path = os.path.join(directory, entry)
                    if not os.path.isfile(os.path.join(path, "zx-package.json")):
                        continue
                    try:
                        package = pkg_manifest.load_package(path)
                    except pkg_manifest.PackageError:
                        continue
                    if package["name"] != name:
                        continue
                    sibling = repository_commit(path)
                    if sibling == wanted:
                        label = os.path.relpath(path, os.path.dirname(root))
                        result = {"commit": sibling, "source": "sibling:" + label}
                        staged = sibling_staged_build(path, sibling, build)
                        if staged is not None:
                            result["build"] = staged
                        return result
                    raise CommandError(
                        "dependency %s is pinned to %s but sibling checkout %s"
                        " is at %s; align the checkout"
                        % (name, wanted[:12], path, sibling[:12])
                    )
            return {"commit": wanted, "source": "manifest"}
        owner, package = pkg_registry.Registry.split_name(name)
        data = reg.manifest_bytes(owner, package, wanted)
        resolved = pkg_registry.Registry.parse_manifest(data, name)
        toolchain = resolved.get("toolchain")
        if (
            resolved.get("commit") != commit
            or not isinstance(toolchain, dict)
            or toolchain.get("commit") != build
        ):
            raise CommandError(
                "dependency %s@%s does not match its registry manifest" % (name, wanted)
            )
        return {"commit": commit, "build": build, "source": "registry"}
    for directory in sibling_directories(root):
        if not os.path.isdir(directory):
            continue
        for entry in sorted(os.listdir(directory)):
            path = os.path.join(directory, entry)
            if not os.path.isfile(os.path.join(path, "zx-package.json")):
                continue
            try:
                package = pkg_manifest.load_package(path)
            except pkg_manifest.PackageError:
                continue
            if package["name"] != name:
                continue
            commit = repository_commit(path)
            label = os.path.relpath(path, os.path.dirname(root))
            result = {"commit": commit, "source": "sibling:" + label}
            staged = sibling_staged_build(path, commit)
            if staged is not None:
                result["build"] = staged
            return result
    owner, package = pkg_registry.Registry.split_name(name)
    latest = reg.latest_manifest_bytes(owner, package)
    if latest is None:
        raise CommandError(
            "dependency %s has no latest manifest; publish it first" % name
        )
    resolved = pkg_registry.Registry.parse_manifest(latest, name)
    toolchain = resolved.get("toolchain")
    build = toolchain.get("commit") if isinstance(toolchain, dict) else None
    result = {"commit": resolved["commit"], "source": "registry"}
    if build is not None:
        result["build"] = build
    return result


def publication_dependencies(root, requested, registry):
    """Describe the installed project inputs or the source peers of a module."""
    if not os.path.isfile(os.path.join(root, "ziran.toml")):
        return {
            name: resolve_dependency(name, wanted, root, registry)
            for name, wanted in sorted(requested.items())
        }
    if os.path.lexists(os.path.join(root, "ziran.local.toml")):
        raise CommandError("unlink local dependencies before staging a project package")
    path = os.path.join(root, "ziran.lock")
    try:
        with open(path, "rb") as handle:
            lock = json.load(handle)
    except (OSError, ValueError) as error:
        raise CommandError("cannot read project lock %s: %s" % (path, error)) from error
    if not isinstance(lock, dict) or lock.get("format") != 3:
        raise CommandError("project publication needs a format 3 ziran.lock")
    if lock.get("sources"):
        raise CommandError("project publication requires registry packages instead of [sources]")
    packages = lock.get("packages")
    if not isinstance(packages, dict):
        raise CommandError("project lock has no packages object")
    dependencies = {}
    for name, wanted in sorted(requested.items()):
        record = packages.get(name)
        commit = record.get("commit") if isinstance(record, dict) else None
        build = record.get("build") if isinstance(record, dict) else None
        digest = record.get("manifest_sha256") if isinstance(record, dict) else None
        if not isinstance(commit, str) or not pkg_manifest.COMMIT_RE.fullmatch(commit):
            raise CommandError("%s has no published commit in ziran.lock" % name)
        if build is not None and not pkg_manifest.COMMIT_RE.fullmatch(build):
            raise CommandError("%s has no valid toolchain build in ziran.lock" % name)
        if not isinstance(digest, str) or not pkg_manifest.SHA256_RE.fullmatch(digest):
            raise CommandError("%s has no published manifest digest in ziran.lock" % name)
        if wanted != "latest" and commit != pkg_manifest.split_version(wanted)[0]:
            raise CommandError("%s is pinned to %s but ziran.lock selects %s" % (name, wanted, commit))
        resolved = {"commit": commit, "source": "registry"}
        if build is not None:
            resolved["build"] = build
        dependencies[name] = resolved
    return dependencies


# ---- build --------------------------------------------------------------


def build_artifacts(root, package, ziran_path, output, commit, dependencies):
    """Build entries and their bundle. The caller checks provenance before staging."""
    os.makedirs(output, exist_ok=True)

    entries = {}
    for key, spec in sorted(package.get("entries", {}).items()):
        image = os.path.join(output, key + ".zx")
        run([ziran_path, "build", spec["source"], "-o", image], cwd=root)
        check_image_header(package, image)
        api = inspect_image(ziran_path, image)
        if not has_runtime_code(api):
            raise CommandError(
                "entry %s produced no runtime code; it is types-only and"
                " cannot be a package entry" % key
            )
        record = {
            "source": spec["source"],
            "kind": spec.get("kind", "library"),
            "file": key + ".zx",
            "sha256": pkg_manifest.sha256_file(image),
            "api": api,
        }
        interface = image + ".d.ts"
        if os.path.isfile(interface):
            record["interface"] = key + ".zx.d.ts"
            record["interface_sha256"] = pkg_manifest.sha256_file(interface)
        entries[key] = record
        print("built %s -> %s" % (key, record["file"]))

    # Publish an inert entry separately; excluded consumers never load the
    # connector image or its imports/assets, even during type resolution.
    for key, spec in sorted(package.get("entries", {}).items()):
        if "capability" not in spec:
            continue
        excluded = next((record for record in entries.values()
                         if record["source"] == spec["excludedSource"]), None)
        if excluded is None:
            raise CommandError("excludedSource must also be a public package entry: " + key)
        entries[key].update(capability=spec["capability"],
                            excludedSource=spec["excludedSource"],
                            excludedFile=excluded["file"])

    host_files, asset_files = pkg_manifest.collect_files(root, package)
    staged = [record["file"] for record in entries.values()]
    staged += [record.get("interface") for record in entries.values() if record.get("interface")]

    publication = {
        "format": 1,
        "name": package["name"],
        "commit": commit,
        "dependencies": dependencies,
        "entries": entries,
    }
    if "imageFormat" in package:
        publication["imageFormat"] = package["imageFormat"]
    if host_files:
        hosts = package.get("hosts", {})
        publication["hosts"] = {
            "service": hosts.get("service"),
            "files": {
                path: pkg_manifest.sha256_file(os.path.join(root, path))
                for path in host_files
            },
        }
        for key in ("native", "link_service"):
            if key in hosts:
                publication["hosts"][key] = hosts[key]
    if asset_files:
        publication["assets"] = {
            "files": {
                path: pkg_manifest.sha256_file(os.path.join(root, path))
                for path in asset_files
            },
        }
    bundled = host_files + asset_files
    if bundled:
        tar_path = os.path.join(output, BUNDLE_NAME)
        pkg_manifest.write_bundle_tar(root, bundled, tar_path)
        publication["bundle"] = {
            "file": BUNDLE_NAME,
            "sha256": pkg_manifest.sha256_file(tar_path),
        }
        staged.append(BUNDLE_NAME)

    return publication, staged


def command_build(options):
    root = find_root(options.root)
    package = pkg_manifest.load_package(root)
    ziran_path = find_ziran(options.ziran, root)
    toolchain_root = os.path.dirname(ziran_path)
    core_commit = repository_commit(toolchain_root)
    inputs = None
    if options.compiler_inputs:
        with open(options.compiler_inputs, encoding="utf-8") as handle:
            inputs = set(json.load(handle))
    core_dirty = toolchain_source_dirty(toolchain_root, inputs)
    commit = repository_commit(root)
    dirty = repository_dirty(root)
    reg = pkg_registry.Registry(options.registry, token=options.token)

    requested = package.get("dependencies", {})
    dependencies = publication_dependencies(root, requested, reg)
    dirty_peers = dirty_sibling_dependencies(root, dependencies)

    output = os.path.abspath(
        options.out
        or os.path.join(root, "build", "packages", pkg_manifest.build_id(commit, core_commit))
    )
    publication, staged = build_artifacts(root, package, ziran_path, output, commit, dependencies)
    toolchain = toolchain_info(ziran_path)
    if toolchain["commit"] != core_commit or repository_commit(root) != commit:
        raise CommandError("package or Ziran toolchain HEAD changed during the build; rebuild")
    if core_dirty or toolchain_source_dirty(toolchain_root, inputs):
        toolchain["dirty"] = True
        print("warning: Ziran toolchain sources are dirty; publish refuses this build")
    publication["toolchain"] = toolchain
    if os.path.isfile(os.path.join(root, "ziran.toml")):
        if publication_dependencies(root, requested, reg) != dependencies:
            raise CommandError("project dependencies changed during the build; rebuild")
    dirty_peers |= dirty_sibling_dependencies(root, dependencies)
    package_dirty = dirty or repository_dirty(root)
    publication["dirty"] = package_dirty or bool(dirty_peers)
    text = json.dumps(publication, sort_keys=True, indent=2) + "\n"
    manifest_path = os.path.join(output, MANIFEST_NAME)
    atomic_write_bytes(manifest_path, text.encode("utf-8"))
    print("staged %d files -> %s" % (len(staged) + 1, output))
    if package_dirty:
        print("warning: package tree is dirty; publish refuses dirty trees")
    if dirty_peers:
        print(
            "warning: peer sources are dirty; publish refuses this build: "
            + ", ".join(sorted(dirty_peers))
        )
    return 0


# ---- publish ------------------------------------------------------------


def artifact_hashes(publication):
    hashes = {}
    for _, record in sorted(publication.get("entries", {}).items()):
        hashes[record["file"]] = record["sha256"]
        if record.get("interface"):
            hashes[record["interface"]] = record["interface_sha256"]
    bundle = publication.get("bundle")
    if bundle:
        hashes[bundle["file"]] = bundle["sha256"]
    return hashes


def read_staged_artifact(directory, filename, expected):
    path = os.path.join(directory, filename)
    try:
        with open(path, "rb") as handle:
            data = handle.read()
    except OSError as error:
        raise CommandError("cannot read staged artifact %s: %s" % (path, error.strerror)) from error
    if pkg_manifest.sha256_bytes(data) != expected:
        raise CommandError("staged artifact differs from its manifest: %s" % path)
    return data


def load_staged_publication(root, directory):
    path = os.path.join(directory, MANIFEST_NAME)
    if not os.path.isfile(path):
        raise CommandError("no staged manifest at %s; run zxpm build first" % path)
    with open(path, "rb") as handle:
        data = handle.read()
    publication = pkg_registry.Registry.parse_manifest(data)
    if publication.get("dirty"):
        raise CommandError(
            "staged build used dirty sources; rebuild with committed package and peer sources"
        )
    toolchain = publication.get("toolchain")
    if not isinstance(toolchain, dict) or toolchain.get("repository") != CORE_REPOSITORY:
        raise CommandError("staged manifest has no %s toolchain" % CORE_REPOSITORY)
    if toolchain.get("dirty"):
        raise CommandError(
            "staged build used dirty Ziran toolchain sources; rebuild with committed sources"
        )
    commit = repository_commit(root)
    if commit != publication.get("commit"):
        raise CommandError(
            "staged build belongs to %s but HEAD is %s; rebuild"
            % (publication.get("commit", "?")[:12], commit[:12])
        )
    if repository_dirty(root):
        raise CommandError("package tree is dirty; publish needs a clean commit")
    package = pkg_manifest.load_package(root)
    if publication.get("imageFormat") != package.get("imageFormat"):
        raise CommandError("staged imageFormat differs from zx-package.json; rebuild")
    pkg_manifest.validate_image_format(publication)
    for filename, expected in artifact_hashes(publication).items():
        path = os.path.join(directory, filename)
        if not os.path.isfile(path) or pkg_manifest.sha256_file(path) != expected:
            raise CommandError("staged artifact differs from its manifest: %s" % path)
    for record in publication.get("entries", {}).values():
        check_image_header(package, os.path.join(directory, record["file"]))
    return data, publication


def ensure_pointer_moves_forward(root, previous, current,
                                 previous_build=None, current_build=None):
    """Refuse to move the stable pointer backwards or across histories.

    A delayed CI job or a stray checkout must never rewind latest to an
    older revision: the new commit must be a descendant of the commit the
    pointer already names.  The one exception is a new build of the same
    module version (a new toolchain): both versions are exact builds of
    the same sources, so the pointer may name the new build.
    """
    if not isinstance(previous, str) or not pkg_manifest.COMMIT_RE.match(previous):
        raise CommandError("latest pointer names no full commit; refusing to overwrite it")
    if previous == current:
        if (previous_build and current_build
                and previous_build != current_build
                and pkg_manifest.COMMIT_RE.match(previous_build)
                and pkg_manifest.COMMIT_RE.match(current_build)):
            return
        raise CommandError(
            "latest already names %s@%s with different bytes; refusing to overwrite"
            % (previous[:12], previous_build or "legacy")
        )
    result = subprocess.run(
        ["git", "-C", root, "merge-base", "--is-ancestor", previous, current],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    if result.returncode != 0:
        raise CommandError(
            "stale publication refused: latest points at %s and %s is not a"
            " descendant in this repository; fetch the history and publish"
            " from the current tip" % (previous[:12], current[:12])
        )


def publication_version(publication):
    """The immutable version a staged publication publishes under."""
    return pkg_manifest.build_id(publication["commit"], publication["toolchain"]["commit"])


def upload_publication(reg, output, data, publication):
    owner, package_name = pkg_registry.Registry.split_name(publication["name"])
    commit = publication["commit"]
    version = publication_version(publication)
    files = artifact_hashes(publication)
    files[MANIFEST_NAME] = pkg_manifest.sha256_bytes(data)
    for filename, expected in files.items():
        if filename == MANIFEST_NAME:
            blob = data
        else:
            blob = read_staged_artifact(output, filename, expected)
        if reg.put_file(owner, package_name, version, filename, blob):
            print("uploaded %s/%s@%s %s" % (owner, package_name, version[:26], filename))
        else:
            print("verified %s/%s@%s %s" % (owner, package_name, version[:26], filename))

    # Verify every uploaded byte before moving the latest pointer.
    for filename, expected in files.items():
        stored = reg.get_file(owner, package_name, version, filename)
        if stored is None:
            raise CommandError("upload did not persist: %s" % filename)
        if pkg_manifest.sha256_bytes(stored) != expected:
            raise CommandError("registry bytes differ for %s; not publishing latest" % filename)


def command_publish(options):
    root = find_root(options.root)
    package = pkg_manifest.load_package(root)
    owner, package_name = pkg_registry.Registry.split_name(package["name"])
    commit = repository_commit(root)
    if options.out:
        output = options.out
    else:
        # The build staged one directory per (commit, toolchain) build.
        # Publish reads what build left behind instead of re-resolving the
        # toolchain, so no launcher is needed to find the staging directory.
        base = os.path.join(root, "build", "packages")
        prefix = commit + "+"
        staged = []
        if os.path.isdir(base):
            staged = sorted(
                entry for entry in os.listdir(base)
                if entry.startswith(prefix)
                and os.path.isfile(os.path.join(base, entry, MANIFEST_NAME))
            )
        if len(staged) == 1:
            output = os.path.join(base, staged[0])
        elif len(staged) > 1:
            raise CommandError(
                "several staged builds of %s: %s; pass --out to choose one"
                % (commit[:12], ", ".join(staged))
            )
        else:
            raise CommandError(
                "no staged build of %s under %s; run zxpm build first"
                % (commit[:12], base)
            )
    data, publication = load_staged_publication(root, output)
    if publication["name"] != package["name"]:
        raise CommandError("staged manifest belongs to another package")
    reg = pkg_registry.Registry(options.registry, token=options.token)
    upload_publication(reg, output, data, publication)

    def validate_previous(previous):
        previous_manifest = pkg_registry.Registry.parse_manifest(previous, package["name"])
        toolchain = previous_manifest.get("toolchain")
        ensure_pointer_moves_forward(
            root,
            previous_manifest.get("commit"),
            commit,
            toolchain.get("commit") if isinstance(toolchain, dict) else None,
            publication["toolchain"]["commit"],
        )

    if reg.put_latest_manifest(owner, package_name, data, validate_previous):
        print("published latest -> %s/%s@%s" % (owner, package_name, commit[:12]))
    else:
        print("latest already points at %s/%s@%s" % (owner, package_name, commit[:12]))
    return 0


def command_publish_group(options):
    """Publish staged versions while keeping one owner's exact peers coherent."""
    packages = {}
    owners = set()
    for root, output in options.package:
        root = find_root(root)
        declared = pkg_manifest.load_package(root)
        owner, package = pkg_registry.Registry.split_name(declared["name"])
        data, manifest = load_staged_publication(root, output)
        if manifest["name"] != declared["name"]:
            raise CommandError("staged manifest belongs to another package: %s" % output)
        if package in packages:
            raise CommandError("duplicate package in publication group: %s" % package)
        owners.add(owner)
        packages[package] = (root, output, data, manifest)
    if len(owners) != 1:
        raise CommandError("a publication group must belong to one package owner")
    owner, = owners
    reg = pkg_registry.Registry(options.registry, token=options.token)
    manifests = {name: data for name, (_, _, data, _) in packages.items()}
    staged_manifests = {name: manifest for name, (_, _, _, manifest) in packages.items()}

    def validate_previous(package, data):
        previous = reg.parse_manifest(data, owner + "/" + package)
        toolchain = previous.get("toolchain")
        ensure_pointer_moves_forward(
            packages[package][0],
            previous.get("commit"),
            staged_manifests[package]["commit"],
            toolchain.get("commit") if isinstance(toolchain, dict) else None,
            staged_manifests[package]["toolchain"]["commit"],
        )

    cached = {}

    def validate_snapshot(index):
        after = staged_manifests.copy()
        for package, pointer in index["packages"].items():
            key = (package, pointer["commit"], pointer.get("build"), pointer["manifest_sha256"])
            if key not in cached:
                data = reg.pinned_manifest_bytes(owner, package, pointer)
                cached[key] = (data, reg.parse_manifest(data, owner + "/" + package))
            data, previous = cached[key]
            if package in staged_manifests:
                if data != manifests[package]:
                    validate_previous(package, data)
            else:
                after[package] = previous
        for manifest in after.values():
            for name, dependency in manifest.get("dependencies", {}).items():
                peer_owner, peer = reg.split_name(name)
                if peer_owner != owner:
                    continue
                resolved = after.get(peer, {})
                if resolved.get("commit") != dependency.get("commit") or (
                    dependency.get("build") is not None
                    and resolved.get("toolchain", {}).get("commit") != dependency["build"]
                ):
                    raise CommandError(
                        "%s requires %s@%s, but the next index selects %s"
                        % (manifest["name"], name, dependency.get("commit"),
                           resolved.get("commit") or "no version")
                )

    current = reg.read_latest_index(owner)
    validate_snapshot(current)
    if options.dry_run:
        print("verified %d staged publications against %s generation %d"
              % (len(packages), owner, current["generation"]))
        return 0
    for _, output, data, manifest in packages.values():
        upload_publication(reg, output, data, manifest)
    for root, _, _, manifest in packages.values():
        if repository_commit(root) != manifest["commit"] or repository_dirty(root):
            raise CommandError("package checkout changed while uploading: %s" % root)
    moved = reg.put_latest_manifests(owner, manifests, validate_previous,
                                     validate_snapshot=validate_snapshot)
    print("%s: %d latest entries moved in one index operation" % (owner, len(moved)))
    return 0


# ---- update -------------------------------------------------------------


def atomic_write_bytes(path, data):
    directory = os.path.dirname(os.path.abspath(path))
    descriptor, temporary = tempfile.mkstemp(dir=directory, prefix=".tmp-")
    try:
        with os.fdopen(descriptor, "wb") as handle:
            handle.write(data)
            handle.flush()
            os.fsync(handle.fileno())
        os.replace(temporary, path)
    except BaseException:
        if os.path.exists(temporary):
            os.unlink(temporary)
        raise


def sdk_home(explicit):
    if explicit:
        return os.path.abspath(explicit)
    if os.environ.get("ZIRAN_SDK_HOME"):
        return os.path.abspath(os.environ["ZIRAN_SDK_HOME"])
    cache = os.environ.get("XDG_CACHE_HOME") or os.path.expanduser("~/.cache")
    return os.path.join(cache, "ziran", "sdk")


def load_lock(path):
    if not os.path.isfile(path):
        return {"format": 1, "packages": {}}
    with open(path, "r", encoding="utf-8") as handle:
        try:
            lock = json.load(handle)
        except ValueError as error:
            raise CommandError("%s is not valid JSON: %s" % (path, error))
    if not isinstance(lock, dict) or lock.get("format") != 1:
        raise CommandError("unsupported lock format: %s" % path)
    if not isinstance(lock.get("packages"), dict):
        raise CommandError("lock has no packages object: %s" % path)
    return lock


def entry_file_names(publication):
    """Every image and interface file the manifest records."""
    names = []
    for key, record in sorted(publication.get("entries", {}).items()):
        names.append(record["file"])
        if record.get("interface"):
            names.append(record["interface"])
    if publication.get("bundle"):
        names.append(publication["bundle"]["file"])
    return names


def version_manifest_conflict(version, publication, name):
    """How a parsed manifest fails to be the publication a version names."""
    commit, build = pkg_manifest.split_version(version)
    if publication.get("commit") != commit:
        return "manifest names %s but %s was requested" % (
            str(publication.get("commit"))[:12],
            commit[:12],
        )
    toolchain = publication.get("toolchain")
    toolchain_commit = toolchain.get("commit") if isinstance(toolchain, dict) else None
    if build is not None and toolchain_commit != build:
        return "manifest build %s does not match the requested %s" % (
            str(toolchain_commit)[:12],
            build[:12],
        )
    return None


def validate_publication(reg, publication, name, ziran_path, workdir, version):
    """Validate structure, every download hash and each image API.

    Downloads resolve at the exact published version (commit or
    commit+build).  Returns each package filename and its validated
    temporary download path.
    """
    commit = publication.get("commit")
    if not isinstance(commit, str) or not pkg_manifest.COMMIT_RE.match(commit):
        raise CommandError("%s: manifest has no full commit" % name)
    toolchain = publication.get("toolchain")
    if (not isinstance(toolchain, dict)
            or toolchain.get("repository") not in CORE_HISTORY_ORIGINS):
        raise CommandError("%s: manifest has unknown Ziran toolchain provenance" % name)
    if not isinstance(toolchain.get("commit"), str) or not pkg_manifest.COMMIT_RE.match(
        toolchain["commit"]
    ):
        raise CommandError("%s: toolchain commit is not a full commit" % name)
    conflict = version_manifest_conflict(version, publication, name)
    if conflict:
        raise CommandError("%s: %s" % (name, conflict))

    owner, package_name = pkg_registry.Registry.split_name(name)
    fetched = {}
    for filename in entry_file_names(publication):
        stored = reg.get_file(owner, package_name, version, filename)
        if stored is None:
            raise CommandError("%s: registry lacks %s@%s/%s" % (name, owner, version[:26], filename))
        suffix = ".zx" if filename.endswith(".zx") else ""
        with tempfile.NamedTemporaryFile(dir=workdir, suffix=suffix, delete=False) as handle:
            handle.write(stored)
            fetched[filename] = handle.name

    validate_artifacts(publication, name, ziran_path, fetched)
    return fetched


def validate_artifacts(publication, name, ziran_path, files):
    """Check images, interfaces and packed host and asset files before extraction."""
    pkg_manifest.validate_image_format(publication)
    for key, record in sorted(publication.get("entries", {}).items()):
        if not pkg_manifest.ENTRY_RE.match(key):
            raise CommandError("%s: invalid entry name %s" % (name, key))
        if record.get("file") != key + ".zx":
            raise CommandError("%s: entry %s image must be %s.zx" % (name, key, key))
        for field in ("sha256", "interface_sha256"):
            if record.get(field) and not pkg_manifest.SHA256_RE.match(record[field]):
                raise CommandError("%s: entry %s has an invalid %s" % (name, key, field))
        if record["kind"] not in ("library", "app"):
            raise CommandError("%s: entry %s kind must be library or app" % (name, key))
        if not isinstance(record.get("api"), dict):
            raise CommandError("%s: entry %s records no API" % (name, key))
        digest = pkg_manifest.sha256_file(files[record["file"]])
        if digest != record["sha256"]:
            raise CommandError(
                "%s: %s sha256 mismatch (manifest %s, actual %s);"
                " the package file was truncated or tampered with"
                % (name, record["file"], record["sha256"], digest)
            )
        check_image_header(publication, files[record["file"]])
        if record.get("interface"):
            digest = pkg_manifest.sha256_file(files[record["interface"]])
            if digest != record["interface_sha256"]:
                raise CommandError("%s: %s sha256 mismatch" % (name, record["interface"]))

    expected_files = {}
    expected_files.update(publication.get("hosts", {}).get("files", {}))
    expected_files.update(publication.get("assets", {}).get("files", {}))
    if expected_files and not publication.get("bundle"):
        raise CommandError("%s: missing bundle for host or asset files" % name)
    if publication.get("bundle"):
        bundle = publication["bundle"]
        digest = pkg_manifest.sha256_file(files[bundle["file"]])
        if digest != bundle["sha256"]:
            raise CommandError("%s: %s sha256 mismatch" % (name, bundle["file"]))
        members = {}
        with tarfile.open(files[bundle["file"]]) as archive:
            for member in archive.getmembers():
                if not member.isfile():
                    raise CommandError("%s: bundle has non-file member %s" % (name, member.name))
                if member.name.startswith("/") or ".." in member.name.split("/"):
                    raise CommandError("%s: bundle member escapes the package: %s" % (name, member.name))
                if member.name in members:
                    raise CommandError("%s: duplicate bundle member %s" % (name, member.name))
                with archive.extractfile(member) as source:
                    members[member.name] = hashlib.file_digest(source, "sha256").hexdigest()
        if members != expected_files:
            raise CommandError("%s: bundle contents do not match the manifest" % name)

    if ziran_path is not None:
        for key, record in sorted(publication.get("entries", {}).items()):
            api = inspect_image(ziran_path, files[record["file"]])
            if api != record["api"]:
                raise CommandError(
                    "%s: entry %s API differs from the manifest" % (name, key)
                )
    else:
        raise CommandError("API validation needs the ./ziran launcher; pass --ziran")


def tree_matches(tree, publication):
    """Whether an installed tree still matches its manifest hashes."""
    with open(os.path.join(tree, MANIFEST_NAME), "rb") as handle:
        if pkg_manifest.sha256_bytes(handle.read()) != pkg_manifest.sha256_bytes(
            json.dumps(publication, sort_keys=True, indent=2).encode("utf-8") + b"\n"
        ):
            return False
    for key, record in publication.get("entries", {}).items():
        path = os.path.join(tree, record["file"])
        if not os.path.isfile(path) or pkg_manifest.sha256_file(path) != record["sha256"]:
            return False
        if record.get("interface"):
            path = os.path.join(tree, record["interface"])
            if not os.path.isfile(path) or pkg_manifest.sha256_file(path) != record["interface_sha256"]:
                return False
    bundle = publication.get("bundle")
    if bundle:
        path = os.path.join(tree, bundle["file"])
        if not os.path.isfile(path) or pkg_manifest.sha256_file(path) != bundle["sha256"]:
            return False
    expected = {}
    expected.update(publication.get("hosts", {}).get("files", {}))
    expected.update(publication.get("assets", {}).get("files", {}))
    for name, digest in expected.items():
        path = os.path.join(tree, name)
        if not os.path.isfile(path) or pkg_manifest.sha256_file(path) != digest:
            return False
    return True


def install_publication(sdk_root, publication, fetched):
    """Install one validated package into the SDK cache atomically."""
    owner, package_name = pkg_registry.Registry.split_name(publication["name"])
    base = os.path.join(sdk_root, owner, package_name)
    os.makedirs(base, exist_ok=True)
    tree = os.path.join(
        base, pkg_manifest.build_id(publication["commit"], publication["toolchain"]["commit"])
    )
    if os.path.isdir(tree):
        if tree_matches(tree, publication):
            return tree, False
        shutil.rmtree(tree)
    stage = tempfile.mkdtemp(dir=base, prefix=".stage-")
    try:
        atomic_write_bytes(os.path.join(stage, MANIFEST_NAME), json.dumps(publication, sort_keys=True, indent=2).encode("utf-8") + b"\n")
        for filename, downloaded in fetched.items():
            target = os.path.join(stage, filename)
            shutil.copy(downloaded, target)
            with open(target, "rb") as handle:
                os.fsync(handle.fileno())
        bundle = publication.get("bundle")
        if bundle:
            with tarfile.open(fetched[bundle["file"]]) as archive:
                for member in archive.getmembers():
                    target = os.path.join(stage, member.name)
                    os.makedirs(os.path.dirname(target), exist_ok=True)
                    with archive.extractfile(member) as source, open(target, "wb") as handle:
                        shutil.copyfileobj(source, handle)
        os.chmod(stage, 0o755)
        try:
            os.rename(stage, tree)
        except OSError:
            if os.path.isdir(tree) and tree_matches(tree, publication):
                shutil.rmtree(stage)
                return tree, False
            raise
    except BaseException:
        if os.path.isdir(stage):
            shutil.rmtree(stage, ignore_errors=True)
        raise
    return tree, True


def lock_record(publication, fetched):
    record = {
        "commit": publication["commit"],
        "build": publication["toolchain"]["commit"],
        "dir": dependency_directory(publication["name"]),
        "toolchain": publication["toolchain"],
        "entries": {},
        "dependencies": publication.get("dependencies", {}),
    }
    for key, entry in publication.get("entries", {}).items():
        locked = {"file": entry["file"], "sha256": entry["sha256"]}
        if "capability" in entry:
            locked.update(capability=entry["capability"], excludedFile=entry["excludedFile"])
        if entry.get("interface"):
            locked["interface"] = entry["interface"]
            locked["interface_sha256"] = entry["interface_sha256"]
        record["entries"][key] = locked
    if publication.get("hosts"):
        hosts = publication["hosts"]
        record["hosts_files"] = hosts["files"]
        for kind in ("service", "native"):
            descriptor = hosts.get(kind)
            if descriptor is None:
                continue
            bundle = publication.get("bundle")
            if not bundle or not isinstance(descriptor, str) or descriptor not in hosts["files"]:
                raise CommandError("host %s descriptor is missing from the package bundle" % kind)
            try:
                with tarfile.open(fetched[bundle["file"]]) as archive:
                    with archive.extractfile(descriptor) as handle:
                        provider = json.load(handle)
            except (OSError, ValueError) as error:
                raise CommandError("cannot read the package host %s descriptor" % kind) from error
            if not isinstance(provider, dict):
                raise CommandError("host %s descriptor must be a JSON object" % kind)
            if kind == "native":
                record_key = "native_module"
            elif pkg_manifest.is_external_service(
                provider, descriptor, "link_service" in hosts
            ):
                record_key = "external_service"
            elif "c" in provider:
                record_key = "c_service"
            elif hosts.get("link_service") is True:
                record_key = "host_service"
            else:
                continue
            provider_name = os.path.basename(os.path.dirname(descriptor)) or record["dir"]
            if (os.path.basename(descriptor) != kind + ".json"
                    or not re.fullmatch(r"[a-z][a-z0-9-]{0,62}", provider_name)):
                raise CommandError("invalid name for locked %s provider" % kind)
            record[record_key] = {"name": provider_name, "descriptor": descriptor}
    if publication.get("assets"):
        record["assets_files"] = publication["assets"]["files"]
    if publication.get("bundle"):
        record["bundle"] = publication["bundle"]
    return record


def pinned_version(reg, owner, package, commit, build):
    """The published version one exact pin resolves to.

    A bare commit names the module version only: a peer recorded from a
    sibling checkout before a build existed, or a legacy lock entry.  The
    registry keeps manifests under build-qualified versions, so when the
    latest row publishes that commit its build completes the pin.
    """
    if build is None:
        row = reg.latest_row(owner, package)
        if row is not None and row.get("commit") == commit:
            build = row.get("build")
    if build is not None and not pkg_manifest.COMMIT_RE.match(build):
        raise CommandError("%s/%s: published build is not a full commit" % (owner, package))
    return commit if build is None else pkg_manifest.build_id(commit, build)


def command_update(options):
    root = os.path.abspath(options.root or os.getcwd())
    if not options.names:
        raise CommandError("update needs at least one --name owner/package")
    reg = pkg_registry.Registry(options.registry, token=options.token)
    ziran_path = find_ziran(options.ziran, root)
    lock_path = os.path.abspath(options.lock or os.path.join(root, DEFAULT_LOCK))
    lock = load_lock(lock_path)
    workdir = tempfile.mkdtemp(prefix="zxpm-update-")
    install_plan = []
    installed = []
    pending = [(name, None) for name in options.names]
    visited = set()
    resolved_commits = {}
    try:
        while pending:
            name, pinned = pending.pop(0)
            marker = (name, pinned)
            if marker in visited:
                continue
            visited.add(marker)
            owner, package_name = pkg_registry.Registry.split_name(name)
            locked = lock["packages"].get(name)
            if pinned is not None:
                commit, build = pkg_manifest.split_version(pinned)
                version = pinned_version(reg, owner, package_name, commit, build)
                data = reg.manifest_bytes(owner, package_name, version)
                origin = "dependency"
            elif locked and not options.latest:
                commit = locked.get("commit")
                if not isinstance(commit, str) or not pkg_manifest.COMMIT_RE.match(commit):
                    raise CommandError("%s: lock entry has no full commit" % name)
                build = locked.get("build")
                if build is not None and not pkg_manifest.COMMIT_RE.match(build):
                    raise CommandError("%s: lock entry has no full build" % name)
                version = pinned_version(reg, owner, package_name, commit, build)
                data = reg.manifest_bytes(owner, package_name, version)
                if pkg_manifest.sha256_bytes(data) != locked.get("manifest_sha256"):
                    raise CommandError(
                        "%s: locked manifest sha256 does not match the registry;"
                        " refusing install" % name
                    )
                origin = "locked"
            else:
                row = reg.latest_row(owner, package_name)
                if row is None:
                    data = None
                else:
                    version = reg.row_version(row)
                    data = reg.pinned_manifest_bytes(owner, package_name, row)
                if data is None:
                    raise CommandError(
                        "%s: no latest manifest published; update fails" % name
                    )
                origin = "latest"
            publication = pkg_registry.Registry.parse_manifest(data, name)
            conflict = version_manifest_conflict(version, publication, name)
            if conflict:
                raise CommandError("%s: %s" % (name, conflict))
            if pinned is not None and publication.get("commit") != pkg_manifest.split_version(pinned)[0]:
                raise CommandError("%s: dependency manifest does not match pinned commit %s" % (name, pinned))
            previous = resolved_commits.get(name)
            if previous is not None and previous != publication["commit"]:
                raise CommandError(
                    "dependency conflict: this update resolved %s@%s but a"
                    " pinned dependency requires %s@%s; republish the"
                    " dependent package so the closure agrees"
                    % (name, previous[:12], name, publication["commit"][:12])
                )
            fetched = validate_publication(reg, publication, name, ziran_path, workdir, version)
            lock["packages"][name] = lock_record(publication, fetched)
            lock["packages"][name]["manifest_sha256"] = pkg_manifest.sha256_bytes(data)
            resolved_commits[name] = publication["commit"]
            install_plan.append((publication, origin, fetched))
            for dependency, resolved in sorted(publication.get("dependencies", {}).items()):
                wanted = resolved["commit"]
                build = resolved.get("build")
                if build is not None:
                    wanted = pkg_manifest.build_id(wanted, build)
                pending.append((dependency, wanted))
        # The SDK stays untouched until every package and peer has been validated.
        cache = sdk_home(options.sdk)
        for publication, origin, fetched in install_plan:
            tree, created = install_publication(cache, publication, fetched)
            installed.append((publication["name"], publication["commit"], origin, tree, created))
    finally:
        shutil.rmtree(workdir, ignore_errors=True)
    atomic_write_bytes(lock_path, (json.dumps(lock, sort_keys=True, indent=2) + "\n").encode("utf-8"))
    for name, commit, origin, tree, created in installed:
        action = "installed" if created else "already present"
        print("%s %s@%s (%s) -> %s" % (action, name, commit[:12], origin, tree))
    print("lock written: %s" % lock_path)
    return 0


# ---- verify -------------------------------------------------------------


def command_verify(options):
    directory = os.path.abspath(options.staged or options.directory)
    manifest_path = os.path.join(directory, MANIFEST_NAME)
    if not os.path.isfile(manifest_path):
        raise CommandError("no manifest.json in %s" % directory)
    with open(manifest_path, "rb") as handle:
        publication = pkg_registry.Registry.parse_manifest(handle.read())
    if options.staged:
        files = {}
        for filename in entry_file_names(publication):
            path = pkg_manifest.relative_path(directory, filename, "staged artifact")
            pkg_manifest.require_file(directory, path, "staged artifact")
            files[filename] = os.path.join(directory, path)
        ziran_path = find_ziran(options.ziran, directory)
        validate_artifacts(publication, publication["name"], ziran_path, files)
        print("verified staged %s@%s in %s" % (
            publication["name"], publication["commit"][:12], directory
        ))
        return 0
    pkg_manifest.validate_image_format(publication)
    if not tree_matches(directory, publication):
        raise CommandError("%s does not match its manifest" % directory)
    ziran_path = find_ziran(options.ziran, directory)
    for key, record in sorted(publication.get("entries", {}).items()):
        image_path = os.path.join(directory, record["file"])
        check_image_header(publication, image_path)
        api = inspect_image(ziran_path, image_path)
        if api != record["api"]:
            raise CommandError("entry %s API differs from the manifest" % key)
    print("verified %s@%s in %s" % (publication["name"], publication["commit"][:12], directory))
    return 0


# ---- peers --------------------------------------------------------------


def dependency_directory(name):
    """Checkout directory for a dependency: the slug without -module."""
    slug = name.split("/", 1)[1]
    if slug.endswith("-module"):
        slug = slug[: -len("-module")]
    return slug


def command_peers(options):
    root = find_root(options.root)
    package = pkg_manifest.load_package(root)
    reg = pkg_registry.Registry(options.registry, token=options.token)
    peers = []
    for name, resolved in publication_dependencies(root, package.get("dependencies", {}), reg).items():
        peer = {
            "name": name,
            "commit": resolved["commit"],
            "source": resolved["source"],
            "dir": dependency_directory(name),
        }
        if resolved.get("build") is not None:
            peer["build"] = resolved["build"]
        peers.append(peer)
    print(json.dumps(peers, sort_keys=True, indent=2))
    return 0


# ---- command line -------------------------------------------------------


def parser():
    program = argparse.ArgumentParser(description="Ziran ZX package tooling")
    sub = program.add_subparsers(dest="command", required=True)

    def common(target):
        target.add_argument("--root", help="package root (default: walk up from cwd)")
        target.add_argument("--registry", help="Gitea base URL (default https://git.waozi.xyz)")
        target.add_argument("--ziran", help="path to the ./ziran launcher")
        target.add_argument(
            "--token",
            help="Gitea token (default ZIRAN_GITEA_TOKEN, then the configured"
            " package-token file)",
        )

    build = sub.add_parser("build", help="build all public entry images")
    common(build)
    build.add_argument("--out", help="staging directory (default build/packages/<commit>+<toolchain>)")
    build.add_argument("--compiler-inputs", metavar="FILE",
                       help="JSON list of the compiler's sources, for many builds of one checkout")

    publish = sub.add_parser("publish", help="publish staged artifacts; latest last")
    common(publish)
    publish.add_argument("--out", help="staging directory (default build/packages/<commit>+<toolchain>)")

    group = sub.add_parser("publish-group", help="publish coherent versions for one owner together")
    common(group)
    group.add_argument("--package", action="append", nargs=2, required=True, metavar=("ROOT", "STAGE"),
                       help="package checkout and its staging directory, once per package")
    group.add_argument("--dry-run", action="store_true", help="validate the projected index without writing")

    update = sub.add_parser("update", help="fetch latest, validate, install, lock")
    common(update)
    update.add_argument("--name", action="append", dest="names", help="owner/package to install")
    update.add_argument("--lock", help="lock file (default ziran-packages.lock in --root)")
    update.add_argument(
        "--sdk", "--cache", dest="sdk", help="SDK cache directory (default ~/.cache/ziran/sdk)"
    )
    update.add_argument("--latest", action="store_true", help="re-resolve latest even when locked")

    verify = sub.add_parser("verify", help="verify a staged build or installed package")
    common(verify)
    source = verify.add_mutually_exclusive_group(required=True)
    source.add_argument("--directory", help="installed package tree with extracted files")
    source.add_argument("--staged", help="build directory with packed host and asset files")

    peers = sub.add_parser("peers", help="resolve peer dependencies to exact commits")
    common(peers)

    return program


def main(argv=None):
    options = parser().parse_args(argv)
    handlers = {
        "build": command_build,
        "publish": command_publish,
        "publish-group": command_publish_group,
        "update": command_update,
        "verify": command_verify,
        "peers": command_peers,
    }
    try:
        return handlers[options.command](options)
    except (CommandError, pkg_manifest.PackageError, pkg_registry.RegistryError, tarfile.TarError) as error:
        print("zxpm: %s" % error, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
