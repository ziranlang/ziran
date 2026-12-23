#!/usr/bin/env python3
"""Apply the same readable source style across the SDK and app repositories."""

import argparse
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
SOURCE_DIRS = ("src", "tools", "modules", "examples", "tests", "android")
IGNORED_DIRS = {".git", "build", "node_modules", "tmp", "__pycache__", "vendor"}
C_EXTENSIONS = {".c", ".h", ".java", ".def"}
WEB_EXTENSIONS = {".ts", ".tsx", ".js", ".mjs", ".css"}


def installed_packages(directory, child):
    """A project's modules/ folder holds installed packages, not its own source."""
    return child == "modules" and (Path(directory) / "ziran.toml").is_file()


def collect(paths, excluded):
    files = set()
    for source in paths:
        path = (ROOT / source).resolve()
        if not path.is_relative_to(ROOT):
            raise ValueError("Formatting paths must be inside the Ziran checkout")
        if path.is_file():
            files.add(path)
            continue
        if not path.is_dir():
            raise ValueError(f"{source}: not found in the Ziran checkout")
        for directory, children, names in os.walk(path):
            children[:] = sorted(
                child for child in children
                if child not in IGNORED_DIRS
                and not installed_packages(directory, child)
                and not any((Path(directory) / child).is_relative_to(item) for item in excluded)
            )
            files.update(Path(directory) / name for name in names)
    return sorted(path for path in files if not any(path.is_relative_to(item) for item in excluded))


def run_formatter(command, files):
    if not files:
        return 0
    # Bounded batches avoid platform command-line limits without parallel workers.
    for start in range(0, len(files), 80):
        result = subprocess.run(command + [str(path) for path in files[start:start + 80]], cwd=ROOT)
        if result.returncode:
            return result.returncode
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Report formatting drift without writing")
    parser.add_argument("--exclude", action="append", default=[], help="Temporarily omit an owned path")
    parser.add_argument("paths", nargs="*", help="Specific source files or directories; default: all source")
    args = parser.parse_args()
    # The packaged CUI source is an exact upstream import, and the linker's list
    # of exports is not C.
    excluded = [ROOT / "modules/cui/upstream", ROOT / "tools/windows/angle.def"]
    excluded.extend((ROOT / item).resolve() for item in args.exclude)
    try:
        files = collect(args.paths or SOURCE_DIRS, excluded)
    except ValueError as error:
        print(f"Nothing was checked. {error}", file=sys.stderr)
        return 1
    native = [path for path in files if path.suffix in C_EXTENSIONS]
    web = [path for path in files if path.suffix in WEB_EXTENSIONS]
    if not native and not web:
        print("Nothing was checked: no C, Java, TS, TSX, JS or CSS file found", file=sys.stderr)
        return 1

    if native:
        configured = os.environ.get("CLANG_FORMAT")
        cache_home = Path(os.environ.get("XDG_CACHE_HOME", ""))
        if not cache_home.is_absolute():
            cache_home = Path.home() / ".cache"
        format_tools = cache_home / "ziran/format-tools"
        compiler = configured or str(format_tools / "bin/clang-format")
        if not Path(compiler).is_file():
            compiler = shutil.which("clang-format-19")
        if not compiler:
            print("Install clang-format 19: python3 -m venv " +
                  shlex.quote(str(format_tools)), file=sys.stderr)
            print(shlex.quote(str(format_tools / "bin/pip")) +
                  " install -r tools/format-requirements.txt", file=sys.stderr)
            return 1
        version = subprocess.check_output([compiler, "--version"], text=True)
        if "version 19." not in version:
            print("Source formatting requires clang-format 19", file=sys.stderr)
            return 1
        mode = ["--dry-run", "--Werror"] if args.check else ["-i"]
        status = run_formatter([compiler, "--style=file"] + mode, native)
        if status:
            return status

    if web:
        prettier = ROOT / "node_modules/.bin/prettier"
        if not prettier.is_file():
            print("Run npm ci to install the pinned source formatter", file=sys.stderr)
            return 1
        scripts = [path for path in web if path.suffix != ".css"]
        expand = ["node", str(ROOT / "tools/expand-control-flow.mjs")]
        if args.check:
            expand.append("--check")
        status = run_formatter(expand, scripts)
        if status:
            return status
        mode = "--check" if args.check else "--write"
        status = run_formatter(
            [str(prettier), "--config", str(ROOT / ".prettierrc.json"),
             "--ignore-path", str(ROOT / ".prettierignore"), mode], web
        )
        if status:
            return status

    print(f"{len(native)} C/Java files and {len(web)} TS/TSX/JS/CSS files: formatting {'verified' if args.check else 'applied'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
