#!/usr/bin/env python3
"""Account for Git source scopes and integrity-pinned dependency archives."""

import argparse
import base64
import codecs
from collections import defaultdict
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tarfile


SOURCE_SUFFIXES = {
    ".c", ".h", ".cc", ".cpp", ".cxx", ".hpp", ".hxx", ".def", ".java",
    ".ts", ".tsx", ".mts", ".cts", ".js", ".jsx", ".mjs", ".cjs",
    ".css", ".zi", ".py", ".sh", ".S", ".s", ".rs", ".go",
}
METRICS = ("files", "bytes", "physical_lines", "nonblank_lines")
SOURCE_NAMES = {"Makefile", "CMakeLists.txt", "Dockerfile"}


def git(repository, *arguments):
    return subprocess.check_output(["git", "-C", str(repository), *arguments])


def selected(name, roots):
    return any(
        root == "." or name == root or name.startswith(root + "/")
        for root in roots
    )


def scope_paths(value, default):
    paths = value if value is not None else default
    if not isinstance(paths, list) or not paths:
        raise ValueError("source roots must be a nonempty list")
    for item in paths:
        if not isinstance(item, str) or not item or "\\" in item:
            raise ValueError("source scopes require relative POSIX paths")
        if item != "." and any(
            part in ("", ".", "..") for part in item.split("/")
        ):
            raise ValueError("source scopes cannot escape or alias their repository")
    return paths


def chunks(stream, size=None):
    remaining = size
    while remaining is None or remaining > 0:
        limit = 65536 if remaining is None else min(65536, remaining)
        data = stream.read(limit)
        if not data:
            if remaining:
                raise ValueError("incomplete source stream")
            break
        if remaining is not None:
            remaining -= len(data)
        yield data


def measure_chunks(parts, name):
    path = Path(name)
    source = path.suffix in SOURCE_SUFFIXES or path.name in SOURCE_NAMES
    digest = hashlib.sha256()
    decoder = codecs.getincrementaldecoder("utf-8")()
    text = True
    size = 0
    physical = 0
    nonblank = 0
    line_nonblank = False
    last_byte = None
    prefix = b""
    for data in parts:
        if len(prefix) < 2:
            prefix = (prefix + data)[:2]
        if prefix == b"#!":
            source = True
        digest.update(data)
        size += len(data)
        physical += data.count(b"\n")
        if data:
            last_byte = data[-1]
        if b"\0" in data:
            text = False
        if not text:
            continue
        try:
            decoded = decoder.decode(data)
        except UnicodeDecodeError:
            text = False
            continue
        # Preserve partial lines across chunks without retaining long source lines.
        lines = decoded.split("\n")
        for index, line in enumerate(lines):
            line_nonblank = line_nonblank or bool(line.strip())
            if index < len(lines) - 1:
                nonblank += line_nonblank
                line_nonblank = False
    if text:
        try:
            decoder.decode(b"", final=True)
        except UnicodeDecodeError:
            text = False
    if last_byte is not None and last_byte != 10:
        physical += 1
        nonblank += line_nonblank
    return {
        "sha256": digest.hexdigest(),
        "bytes": size,
        "source": source,
        "text": text,
        "physical_lines": physical if text else 0,
        "nonblank_lines": nonblank if text else 0,
    }


def measure(data, name):
    return measure_chunks([data], name)


def tree(repository, revision):
    entries = []
    listing = git(repository, "ls-tree", "-rz", "--full-tree", revision)
    for item in listing.split(b"\0"):
        if item:
            header, name = item.split(b"\t", 1)
            mode, kind, oid = header.decode().split()
            entries.append((name.decode(), mode, kind, oid))
    return entries


def worktree_state(repository):
    return git(repository, "status", "--porcelain=v1", "-z", "--untracked-files=all")


def fingerprint(path):
    stat = path.stat()
    return stat.st_size, stat.st_mtime_ns, stat.st_ino


def archive_hashes(stream, integrity):
    algorithm, encoded = integrity.split("-", 1)
    if algorithm not in ("sha256", "sha384", "sha512"):
        raise ValueError("archive integrity requires SHA-256, SHA-384 or SHA-512")
    expected = base64.b64decode(encoded, validate=True)
    digest = hashlib.new(algorithm)
    sha256 = hashlib.sha256()
    for data in chunks(stream):
        digest.update(data)
        sha256.update(data)
    if digest.digest() != expected:
        raise ValueError("archive content does not match its declared integrity")
    return sha256.hexdigest()


def archive_component(spec, manifest_directory):
    archive = (manifest_directory / spec["archive"]).resolve(strict=True)
    roots = scope_paths(spec.get("roots"), ["."])
    excludes = scope_paths(spec["exclude"], []) if spec.get("exclude") else []
    prefix = spec.get("archive_prefix", ".")
    scope_paths([prefix], ["."])
    initial = fingerprint(archive)
    files = []
    omitted = []
    seen = set()
    with archive.open("rb") as stream:
        sha256 = archive_hashes(stream, spec["integrity"])
        stream.seek(0)
        # Read the payload in place; never extract dependency source or links.
        with tarfile.open(fileobj=stream, mode="r|*") as payload:
            for entry in payload:
                if entry.isdir():
                    continue
                name = entry.name
                scope_paths([name], ["."])
                if prefix != ".":
                    if not name.startswith(prefix + "/"):
                        raise ValueError(f"archive entry outside prefix: {name}")
                    name = name[len(prefix) + 1:]
                if name in seen:
                    raise ValueError(f"duplicate archive entry: {name}")
                seen.add(name)
                if not selected(name, roots) or selected(name, excludes):
                    continue
                if not entry.isfile():
                    omitted.append({
                        "path": name,
                        "reason": "nonregular archive entry; not followed",
                    })
                    continue
                with payload.extractfile(entry) as source:
                    measured = measure_chunks(chunks(source, entry.size), name)
                files.append({"path": name, **measured})
    if initial != fingerprint(archive):
        raise ValueError(f"archive changed during source accounting: {archive}")
    return {
        "name": spec["name"], "category": spec["category"],
        "snapshot": "archive", "archive": str(archive),
        "integrity": spec["integrity"], "archive_sha256": sha256,
        "archive_prefix": prefix, "roots": roots, "exclude": excludes,
        "gitlinks": [], "omitted": omitted, "files": sorted(
            files, key=lambda item: item["path"]
        ),
    }


def component(spec, manifest_directory):
    repository = (manifest_directory / spec["repository"]).resolve(strict=True)
    top = Path(git(repository, "rev-parse", "--show-toplevel").decode().strip()).resolve()
    if repository != top:
        raise ValueError(f"component repository must be its Git root: {repository}")
    roots = scope_paths(spec.get("roots"), ["."])
    excludes = scope_paths(spec["exclude"], []) if spec.get("exclude") else []
    revision = spec.get("revision")
    if revision is not None and (not isinstance(revision, str) or not revision):
        raise ValueError("revision must be a Git revision or null for the working tree")
    commit = git(
        repository, "rev-parse", "--verify", (revision or "HEAD") + "^{commit}"
    ).decode().strip()
    before = worktree_state(repository) if revision is None else None
    entries = tree(repository, commit)
    gitlinks = [
        {"path": name, "commit": oid}
        for name, _, kind, oid in entries
        if kind == "commit"
        and selected(name, roots)
        and not selected(name, excludes)
    ]
    if revision is None:
        names = git(
            repository, "ls-files", "--cached", "--others",
            "--exclude-standard", "-z"
        ).decode().split("\0")
        entries = [
            (name, None, None, None) for name in sorted(set(names)) if name
        ]
    files = []
    omitted = []
    fingerprints = {}
    reader = None
    try:
        if revision is not None:
            reader = subprocess.Popen(
                ["git", "-C", str(repository), "cat-file", "--batch"],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            )
        for name, mode, kind, oid in entries:
            if not selected(name, roots) or selected(name, excludes):
                continue
            path = repository / name
            if revision is None:
                if path.is_dir():
                    continue
                if path.is_symlink():
                    omitted.append({
                        "path": name, "reason": "symbolic link; target not followed"
                    })
                    continue
                if not path.exists():
                    omitted.append({
                        "path": name, "reason": "deleted from working tree"
                    })
                    continue
                initial = fingerprint(path)
                with path.open("rb") as stream:
                    measured = measure_chunks(chunks(stream), name)
                if initial != fingerprint(path):
                    raise ValueError(f"source changed while reading: {path}")
                fingerprints[path] = initial
            else:
                if kind == "commit":
                    continue
                if mode == "120000":
                    omitted.append({
                        "path": name, "reason": "symbolic link; target not followed"
                    })
                    continue
                reader.stdin.write((oid + "\n").encode())
                reader.stdin.flush()
                header = reader.stdout.readline().decode().split()
                if len(header) != 3 or header[1] != "blob":
                    raise ValueError(f"cannot read Git blob: {name}")
                measured = measure_chunks(
                    chunks(reader.stdout, int(header[2])), name
                )
                if reader.stdout.read(1) != b"\n":
                    raise ValueError(f"incomplete Git blob: {name}")
            files.append({"path": name, **measured})
    finally:
        if reader is not None:
            reader.stdin.close()
            reader.stdout.close()
            if reader.wait() != 0:
                raise ValueError("Git object reader failed")
    if revision is None:
        for path, initial in fingerprints.items():
            if initial != fingerprint(path):
                raise ValueError(f"source changed during source accounting: {path}")
        head = git(repository, "rev-parse", "HEAD").decode().strip()
        if before != worktree_state(repository) or commit != head:
            raise ValueError(
                f"repository changed during source accounting: {repository}"
            )
    return {
        "name": spec["name"], "category": spec["category"],
        "repository": str(repository), "commit": commit,
        "snapshot": "working-tree" if revision is None else "commit",
        "dirty": bool(before) if before is not None else None,
        "worktree_status_sha256": (
            hashlib.sha256(before).hexdigest() if before is not None else None
        ),
        "roots": roots, "exclude": excludes, "gitlinks": gitlinks,
        "omitted": omitted, "files": files,
    }


def snapshot(spec, directory):
    components = [component(item, directory) for item in spec["components"]]
    components.extend(
        archive_component(item, directory) for item in spec.get("archives", [])
    )
    seen = set()
    totals = defaultdict(lambda: dict.fromkeys(METRICS, 0))
    snapshot_digest = hashlib.sha256()
    for item in components:
        for file in item["files"]:
            identity = (item.get("repository") or item["archive"], file["path"])
            if identity in seen:
                raise ValueError(f"overlapping components double count {identity}")
            seen.add(identity)
            record = [item["name"], file["path"], file["sha256"]]
            snapshot_digest.update(
                json.dumps(record, ensure_ascii=False).encode() + b"\n"
            )
            if file["source"]:
                if not file["text"]:
                    raise ValueError(f"source is not UTF-8 text: {identity}")
                row = totals[item["category"]]
                row["files"] += 1
                for metric in METRICS[1:]:
                    row[metric] += file[metric]
    # Independent repositories can change while later components are read.
    # Reject a mixed snapshot instead of treating old counts as current evidence.
    for item in components:
        if item["snapshot"] == "archive":
            with Path(item["archive"]).open("rb") as stream:
                digest = archive_hashes(stream, item["integrity"])
            if digest != item["archive_sha256"]:
                raise ValueError(
                    f"archive changed between components: {item['archive']}"
                )
            continue
        if item["snapshot"] != "working-tree":
            continue
        repository = Path(item["repository"])
        status = hashlib.sha256(worktree_state(repository)).hexdigest()
        head = git(repository, "rev-parse", "HEAD").decode().strip()
        if status != item["worktree_status_sha256"] or head != item["commit"]:
            raise ValueError(f"repository changed between components: {repository}")
        for file in item["files"]:
            file_digest = hashlib.sha256()
            with (repository / file["path"]).open("rb") as stream:
                for data in chunks(stream):
                    file_digest.update(data)
            if file_digest.hexdigest() != file["sha256"]:
                raise ValueError(f"source changed between components: {file['path']}")
    return {
        "name": spec["name"],
        "snapshot_sha256": snapshot_digest.hexdigest(),
        "source_totals_by_category": dict(totals),
        "components": components,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "manifest", type=Path,
        help="Explicit snapshot/component scopes in JSON",
    )
    parser.add_argument(
        "--output", required=True, type=Path,
        help="Private output outside all measured repositories",
    )
    args = parser.parse_args()
    manifest = args.manifest.resolve(strict=True)
    spec = json.loads(manifest.read_text())
    output = args.output.resolve()
    for scope in spec["snapshots"]:
        for item in scope["components"]:
            repository = (manifest.parent / item["repository"]).resolve()
            if output.is_relative_to(repository):
                raise ValueError(
                    "source-account output must stay outside measured repositories"
                )
        for item in scope.get("archives", []):
            if output == (manifest.parent / item["archive"]).resolve():
                raise ValueError("source-account output cannot overwrite an archive")
    result = {
        "schema": 1,
        "scope": "Explicit repository scopes, not compiler reachability or feature equivalence.",
        "line_definition": (
            "Physical LF-delimited lines; final unterminated line counted. "
            "Nonblank includes comments. Not semantic SLOC."
        ),
        "limits": [
            "Source scopes and all external dependencies need separate review.",
            "Gitlinks are disclosed, not recursively included; "
            "list each independent repository as a component.",
            "Working trees include tracked and nonignored untracked files, "
            "exclude deleted files and never follow symbolic links.",
            "Archives count verified packaged payloads, including generated source; "
            "they do not prove production reachability or include install-time output.",
            "No parity, performance or improvement claim follows from these counts.",
        ],
        "manifest_sha256": hashlib.sha256(manifest.read_bytes()).hexdigest(),
        "snapshots": [
            snapshot(item, manifest.parent) for item in spec["snapshots"]
        ],
    }
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n")
    for item in result["snapshots"]:
        print(
            item["name"],
            json.dumps(item["source_totals_by_category"], sort_keys=True),
        )
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (
        ValueError, KeyError, OSError, tarfile.TarError,
        subprocess.CalledProcessError,
    ) as error:
        print(f"source-account: {error}", file=sys.stderr)
        sys.exit(1)
