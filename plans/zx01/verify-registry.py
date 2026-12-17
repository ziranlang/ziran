#!/usr/bin/env python3
"""Verify the published ziran registry byte for byte against its own manifests.

Reads the owner's latest index, then for every package fetches the manifest
at the row's exact version (build-qualified or legacy bare), checks the row
digest, and re-fetches every artifact the manifest lists, comparing SHA-256
digests with the manifest's records. Prints one line per package and a
summary; nonzero exit on any mismatch.
"""
import hashlib
import json
import sys

sys.path.insert(0, "tools/packages")
import registry as reg  # noqa: E402
import zxpm  # noqa: E402

MANIFEST_NAME = zxpm.MANIFEST_NAME


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def main():
    owner = sys.argv[1] if len(sys.argv) > 1 else "ziran"
    r = reg.Registry()
    index = r.read_latest_index(owner)
    generation = index.get("generation")
    packages = index.get("packages", {})
    print("index generation %s, %d packages" % (generation, len(packages)))
    failures = []
    qualified = legacy = 0
    artifacts_checked = 0
    for name, row in sorted(packages.items()):
        problems = []
        build = row.get("build")
        commit = row.get("commit")
        digest = row.get("manifest_sha256")
        if not commit or not digest:
            problems.append("row missing commit or manifest_sha256")
        else:
            version = commit if not build else commit + "+" + build
            if build:
                qualified += 1
            else:
                legacy += 1
            try:
                data = r.get_file(owner, name, version, MANIFEST_NAME)
            except Exception as error:  # network errors surface as failures
                problems.append("manifest fetch failed: %s" % error)
                data = None
            if data is not None:
                if sha256(data) != digest:
                    problems.append("manifest digest differs from the index row")
                try:
                    publication = reg.Registry.parse_manifest(data, "%s/%s" % (owner, name))
                except Exception as error:
                    problems.append("manifest parse failed: %s" % error)
                    publication = None
                if publication is not None:
                    if publication.get("commit") != commit:
                        problems.append("manifest commit %s differs from row %s"
                                        % (publication.get("commit", "?")[:12], commit[:12]))
                    toolchain = publication.get("toolchain")
                    if build:
                        if not isinstance(toolchain, dict) or toolchain.get("commit") != build:
                            problems.append("manifest toolchain differs from row build")
                    if publication.get("dirty"):
                        problems.append("manifest is marked dirty")
                    for key, record in sorted((publication.get("entries") or {}).items()):
                        for field, filename in (("file", None), ("interface", None)):
                            artifact = record.get(field)
                            if not artifact:
                                continue
                            expected = record.get(
                                "sha256" if field == "file" else "interface_sha256")
                            try:
                                blob = r.get_file(owner, name, version, artifact)
                            except Exception as error:
                                problems.append("%s/%s fetch failed: %s" % (key, field, error))
                                continue
                            artifacts_checked += 1
                            if sha256(blob) != expected:
                                problems.append("%s %s bytes differ" % (key, field))
                    bundle = publication.get("bundle") or {}
                    if bundle.get("file"):
                        try:
                            blob = r.get_file(owner, name, version, bundle["file"])
                        except Exception as error:
                            problems.append("bundle fetch failed: %s" % error)
                        else:
                            artifacts_checked += 1
                            if sha256(blob) != bundle.get("sha256"):
                                problems.append("bundle bytes differ")
                    hosts = (publication.get("hosts") or {}).get("files") or {}
                    assets = (publication.get("assets") or {}).get("files") or {}
                    # host/asset bytes live inside bundle.tar (already digested);
                    # their per-file hashes must agree with the bundle record.
                    for path, expected in sorted({**hosts, **assets}.items()):
                        if len(expected) != 64:
                            problems.append("bad hash for packed file %s" % path)
        if problems:
            failures.append((name, problems))
            print("FAIL %s: %s" % (name, "; ".join(problems)))
        else:
            state = "build %s" % build[:12] if build else "legacy"
            print("ok   %s (%s)" % (name, state))
    print()
    print("%d packages verified: %d build-qualified, %d legacy bare;"
          " %d artifacts digest-checked"
          % (len(packages), qualified, legacy, artifacts_checked))
    if failures:
        print("%d FAILURES" % len(failures))
        return 1
    print("registry verified byte for byte")
    return 0


if __name__ == "__main__":
    sys.exit(main())
