#!/usr/bin/env python3
"""Ziran writes what it builds only to build folders. A file that names the user's cache is an
error here, unless the list below tells what it does there."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
CACHE = r"""CACHE_HOME|LOCALAPPDATA|host_cache_home|[/"']\.cache\b"""
ALLOWED = {
    "docs/compiler-cache.md": "what older versions did",
    "modules/files/README.md": "files of an app",
    "modules/files/audit/README.md": "files of an app",
    "modules/files/workspace.c": "files of an app",
    "modules/react/pictures_curl.h": "pictures of an app",
    "src/compiler/driver/packages/old_cache.c": "removes what older versions left",
    "src/compiler/frontends/go/os_calls.h": "os.UserCacheDir",
    "src/compiler/gpu/pipeline_cache.h": "what the GPU driver compiled",
    "src/compiler/gpu/README.md": "what the GPU driver compiled",
    "src/platform/files.h": "where the cache is",
    "src/platform/posix/files.c": "where the cache is",
    "src/platform/windows/files.c": "locks",
    "tools/private-app": "an empty cache for a test",
    "zx-runner/install.py": "the place of installed programs on Windows",
    "zx-runner/src/zx/apps.c": "the place of installed programs on Windows",
}
# Tests give their programs an empty cache. Benchmarks also describe earlier versions.
SKIPPED = [":!tests", ":!*/tests/*", ":!*test*.sh", ":!.github", ":!.gitea", ":!site", ":!*.json",
           ":!*.jsonl", ":!*.html", ":!CHANGELOG.md", ":!AGENTS.md", ":!*/CHANGELOG.md", ":!vendor"]


def named(repository):
    done = subprocess.run(["git", "grep", "--threads=1", "-lIE", CACHE, "--", ".", *SKIPPED], cwd=repository,
                          capture_output=True, text=True)
    assert done.returncode < 2, done.stderr
    return [str((repository / name).relative_to(ROOT)) for name in done.stdout.splitlines()]


def main():
    repositories = [ROOT, *(ROOT / line.split("\t")[1] for line in subprocess.run(
        ["git", "ls-files", "--stage"], cwd=ROOT, check=True, capture_output=True,
        text=True).stdout.splitlines() if line.startswith("160000"))]
    repositories += [path.parent for path in (ROOT / "modules").glob("*/.git")]
    repositories += [path.parent for path in (ROOT / "src/compiler/frontends").glob("*/.git")]
    # A submodule starts its own pathspec at its root. Apply the SDK's tests
    # exclusion before crossing into the separately checked-out coverage suite.
    repositories = [path for path in repositories
                    if not path.is_relative_to(ROOT / "tests") and (path / ".git").exists()]
    with ThreadPoolExecutor(max_workers=4) as pool:
        found = sorted(name for names in pool.map(named, repositories) for name in names)
    wrong = [name for name in found if name not in ALLOWED]
    if wrong:
        sys.exit("Build results belong in the build folder of their module, see "
                 "docs/compiler-cache.md.\nThese files name the user's cache: " + ", ".join(wrong))
    print(f"PASS {len(repositories)} repositories write build results only to build folders")


if __name__ == "__main__":
    main()
