#!/usr/bin/env python3
"""Compile the C and LLVM units of an Android app for one ABI and link them.

Usage: android-objects.py TARGET ENTRY OUT COMPILER LINKER [ARGUMENT...] < UNITS

COMPILER is ziran-compile. UNITS has the folder, the source and the command of each unit,
every word followed by NUL, and an empty word after each unit. The objects stay in the build
folders of their modules. OUT gets a copy as N.o, and LINKER links them in OUT, where the
argument @objects stands. BUILD, PROJECT, SQLITE and CRYPTO_PREFIX name the folders that
have another path in every project.
"""
import concurrent.futures
from contextlib import ExitStack
import hashlib
import importlib.util
import itertools
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

spec = importlib.util.spec_from_file_location("compiler_cache", Path(__file__).with_name("compiler-cache.py"))
parts = importlib.util.module_from_spec(spec)
spec.loader.exec_module(parts)

FOLDERS = {"BUILD": "build", "SQLITE": "sqlite", "CRYPTO_PREFIX": "openssl", "PROJECT": "project"}


def read_units(stream):
    words = stream.read().decode().split("\0")
    groups = itertools.groupby(words, bool)
    return [tuple(group) for filled, group in groups if filled]


def object_key(source, preprocessed, tools, flags):
    """Every project gets the same object, so the key has the names that Clang writes into
    it instead of the real folders."""
    normalized = []
    for flag in flags if source.endswith(".ll") else parts.code_flags(flags):
        for name, shown in FOLDERS.items():
            if os.environ.get(name):
                flag = flag.replace(os.environ[name], "/ziran-android-" + shown)
        normalized.append(flag)
    digest = hashlib.sha256(json.dumps(["android-object-3", tools, normalized]).encode())
    if source.endswith(".ll"):
        digest.update(preprocessed)
        return digest.hexdigest()
    # Match Clang's map of file names, including those of single packages. More specific
    # prefixes come first, and the last flag for a prefix counts.
    maps = dict(flag.split("=", 2)[1:] for flag in flags
                if flag.startswith(("-ffile-prefix-map=", "-fdebug-prefix-map=")))
    maps = [(os.fsencode(old), os.fsencode(new)) for old, new in sorted(maps.items(), reverse=True)]

    def shown(match):
        file = match[2]
        for old, new in maps:
            if file.startswith(old):
                return match[1] + new + file[len(old):] + match[3]
        return match[0]

    # Only the names in line markers. A text in the source with a real path keeps its value.
    digest.update(re.sub(rb'^(#\s+\d+\s+")([^"\n]*)(")', shown, preprocessed, flags=re.M))
    return digest.hexdigest()


class Unit:
    def __init__(self, number, folder, source, *command):
        self.number, self.folder, self.source, self.command = number, folder, source, command
        self.path = os.path.join(folder, source)
        # These depend on the services that the app uses.
        build = os.environ["BUILD"] + "/"
        self.own = self.path.startswith(build) or any(
            flag == "-include" and file.startswith(build) for flag, file in zip(command, command[1:]))

    def examine(self, tmp, tools):
        """Take the object if it is still right."""
        self.dependencies = []
        if self.source.endswith(".ll"):
            text = Path(self.path).read_bytes()
        else:
            # A file, since Clang reports what it cannot find only after some output.
            preprocessed, rule = tmp / f"{self.number}.i", tmp / f"{self.number}.d"
            parts.run([*self.command, "-E", self.source, "-o", preprocessed, "-MD", "-MF", rule, "-MT", "unit"],
                      cwd=self.folder, check=True)
            text = preprocessed.read_bytes()
            self.dependencies = [os.path.join(self.folder, name) for name in parts.read_dependencies(rule)]
            preprocessed.unlink()
            rule.unlink()
        self.key = object_key(self.source, text, tools, self.command)
        self.object = parts.take(self.place, self.key)
        return self.object is not None

    def compile(self, stages):
        """Make the object in its locked folder, unless another build has made it meanwhile."""
        self.object = parts.take(self.place, self.key)
        if self.object is None:
            staged = stages[self.place.parent] / f"{self.number}.o"
            parts.run([*self.command, "-c", self.source, "-o", staged], cwd=self.folder, check=True)
            # Generated units have a new path in every project, and tidy() knows them.
            parts.replace(staged, self.place, self.key, "" if self.own else self.path)
            self.object = parts.take(self.place, self.key)


def find_places(units, compiler, target, entry):
    """Give each unit the place of its object, and return the folder of the app itself."""
    sources = [os.path.realpath(unit.path) for unit in units if not unit.own]
    listed = subprocess.run([compiler, "--parts", target, os.environ["PROJECT"], entry], check=True,
                            input="\n".join(sources), stdout=subprocess.PIPE, text=True).stdout.splitlines()
    folder = Path(listed[0]) / "units"
    places = iter(listed[1:])
    for unit in units:
        unit.place = folder / (Path(unit.source).stem + ".o") if unit.own else Path(next(places))
    return folder


def compile_units(units, tools, tmp, stack):
    """Return how many objects were there already."""
    begun = time.time_ns()
    with parts.parallel_jobs(len(units)) as workers, \
            concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        ordered = sorted(units, key=lambda unit: os.stat(unit.path).st_size, reverse=True)
        found = list(pool.map(lambda unit: unit.examine(tmp, tools), ordered))
        missing = [unit for unit, there in zip(ordered, found) if not there]
        folders = {unit.place.parent for unit in missing}
        with parts.locked(folders), ExitStack() as staged:
            for folder in folders:
                parts.remove_orphans(folder)
            stages = {folder: parts.staging(staged, folder) for folder in folders}
            list(pool.map(lambda unit: unit.compile(stages), missing))
    for unit in units:
        stack.callback(os.close, unit.object)
    parts.refuse_changes([name for name in {name for unit in units for name in unit.dependencies}
                          if parts.newer(name, begun)])
    return len(units) - len(missing)


def main():
    target, entry, out, compiler, *link = sys.argv[1:]
    out = Path(out)
    units = [Unit(number, *words) for number, words in enumerate(read_units(sys.stdin.buffer), 1)]
    folder = find_places(units, compiler, target, entry)
    started = time.monotonic()
    clang = Path(shutil.which(link[0]))
    tools = [parts.checksum(clang), parts.checksum(clang.with_name("clang"))]
    with ExitStack() as stack:
        tmp = out / "work"
        tmp.mkdir()
        stack.callback(shutil.rmtree, tmp)
        reused = compile_units(units, tools, tmp, stack)
        objects = [f"{unit.number}.o" for unit in units]
        for unit, name in zip(units, objects):
            shutil.copyfile(f"/proc/self/fd/{unit.object}", out / name)
        compiled = time.monotonic()
        with parts.locked([folder]):
            # The names of the objects are in the code, so they are the same in every project.
            at = link.index("@objects")
            passed = [flag for flag in link if flag.startswith("-Wl,-mllvm")]
            identity = [parts.checksum(clang.with_name("ld.lld")), passed]
            with ExitStack() as staged, \
                    parts.thinlto(folder, parts.staging(staged, folder), identity, len(units)) as options:
                parts.run([*link[:at], *objects, *link[at + 1:], *options], cwd=out, check=True)
            used = {name for unit in units if unit.own
                    for name in (unit.place.name, parts.note(unit.place).name)}
            for path in folder.iterdir():
                if path.is_file() and path.name not in used:
                    path.unlink()
    if os.environ.get("ZIRAN_BUILD_TIMINGS") == "1":
        print(f"{target}: units={len(units)} reused={reused} compile={compiled - started:.3f}s "
              f"link={time.monotonic() - compiled:.3f}s", file=sys.stderr)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        # The compiler or linker has already written its message.
        sys.exit(error.returncode)
