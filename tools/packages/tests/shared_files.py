#!/usr/bin/env python3
"""Package images hold equal copies of shared files, and an app keeps one of them.

Every package image contains the files it imports from other packages. An app that
uses two such packages, or that brings the same file itself through a language's
standard library, must end up with a single module and a single state.
"""
import hashlib
import itertools
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

SDK = Path(__file__).resolve().parents[3]
HEADER = '#include <ziran_value.h>\n'


def ziran(cwd, *args, cache, ok=True):
    result = subprocess.run([str(SDK / "ziran"), *args], cwd=cwd, capture_output=True,
                            text=True, env={**os.environ, "XDG_CACHE_HOME": str(cache)})
    assert (result.returncode == 0) == ok, result.stdout + result.stderr
    return result.stdout + result.stderr


def package(root, name, sources, needs=()):
    folder = root / name
    folder.mkdir(parents=True)
    (folder / "zx-package.json").write_text(json.dumps({
        "format": 1, "name": f"test/{name}",
        "dependencies": {f"test/{need}": "1" * 40 for need in needs},
        "entries": {name: {"source": next(iter(sources)), "kind": "library"}}}))
    for path, text in sources.items():
        (folder / path).write_text(text)
    return folder


def modules(image, cache):
    return json.loads(ziran(image.parent, "inspect", image.name, "--details", cache=cache))


def copy_of(image, name, cache):
    """What the linker compares, except the operands it relocates."""
    graph = modules(image, cache)
    index = next(i for i, m in enumerate(graph["modules"]) if m["id"] == name)
    module = graph["modules"][index]
    return module["slots"], module["exports"], [
        {key: function[key] for key in
         ("name", "parameters", "result", "captures", "locals", "registers", "instructions")}
        for function in graph["functionTable"] if function["module"] == index]


with tempfile.TemporaryDirectory(prefix="ziran-shared-files-") as directory:
    work = Path(os.path.realpath(directory))
    cache = work / "cache"
    counter = (
        '#include <errno.h>\n#include <stdlib.h>\n' + HEADER +
        'static double count;\n'
        'zx_value next(void) { errno = 0; return zxv_number(++count); }\n'
        'zx_value failed(void) { return zxv_number(errno); }\n'
        'static zx_value twice(zx_value f) { return zxv_call1(f, zxv_call0(f)); }\n'
        'zx_value call_twice(zx_value f) { return twice(f); }\n')
    use = 'zx_value {0}(void) {{ return zxv_call0(zxv_import("test/shared/shared.c", "next")); }}\n'
    package(work, "shared", {"shared.c": counter})
    # A neighbour with its own errno, one that jumps, and one without any C.
    plain = package(work, "plain", {"plain.ts":
        'import { next } from "test/shared/shared.c";\n'
        'export function plain(): any { return (next as any)(); }\n'}, ["shared"])
    state = package(work, "state", {
        "state.ts": 'export { state } from "./state.c";\n',
        "state.c": '#include <errno.h>\n#include <stdlib.h>\n' + HEADER +
                   'static int fails(void) { errno = 7; return errno; }\n'
                   'static void unused(void) {}\n'
                   'zx_value state(void) { atexit(unused); fails(); srand(3);\n'
                   '  return zxv_call0(zxv_import("test/shared/shared.c", "next")); }\n'},
        ["shared"])
    jumps = package(work, "jumps", {"jumps.c":
        '#include <setjmp.h>\n' + HEADER +
        'static jmp_buf out;\nstatic void leave(void) { longjmp(out, 2); }\n'
        'zx_value jumps(void) { if (!setjmp(out)) { leave(); }\n'
        '  return zxv_call0(zxv_import("test/shared/shared.c", "next")); }\n'}, ["shared"])
    entries = {"plain": plain / "plain.ts", "state": state / "state.ts",
               "jumps": jumps / "jumps.c"}
    app = work / "app"
    app.mkdir()
    for name, source in entries.items():
        ziran(source.parent, "build", source.name, "-o", str(app / f"{name}.zx"), cache=cache)
    shared = "package://test/shared/shared.c"
    copies = {name: copy_of(app / f"{name}.zx", shared, cache) for name in entries}
    assert copies["plain"] == copies["state"] == copies["jumps"], copies
    print("PASS a shared file compiles alike beside any other file")

    for order in (["plain", "state", "jumps"], ["jumps", "state", "plain"]):
        (app / "main.ts").write_text(
            'import { print } from "ziran";\n' +
            "".join(f'import * as {name} from "./{name}.zx";\n' for name in order) +
            "export function main() { print(" +
            ", ".join(f"({name} as any).{name}()" for name in order) + "); }\n")
        ziran(app, "build", "main.ts", "-o", "main.zx", cache=cache)
        found = [m["id"] for m in modules(app / "main.zx", cache)["modules"]]
        assert found.count(shared) == 1, found
        assert ziran(app, "run", "main.zx", cache=cache).split() == ["1", "2", "3"]
    print("PASS packages share one state in both import orders")

    # A jump can cross files of another package, but not a file that never jumps.
    package(work, "deep", {
        "leaf.c": '#include "deep.h"\nvoid leaf(jmp_buf *out) { longjmp(*out, 6); }\n',
        "middle.c": '#include "deep.h"\nint middle(jmp_buf *out) { leaf(out); return 50; }\n',
        "through.c": 'int through(void (*f)(void)) { f(); return 77; }\n',
        "deep.h": '#include <setjmp.h>\n#include <stdlib.h>\nvoid leaf(jmp_buf *);\n'})
    crossing = package(work, "crossing", {
        "crossing.ts": "".join(f'import "test/deep/{name}.c";\n'
                               for name in ("leaf", "middle", "through")) +
                       'export { inner, back } from "./crossing.c";\n',
        "crossing.c": '#include <setjmp.h>\n' + HEADER +
                      'int middle(jmp_buf *);\nint through(void (*)(void));\n'
                      'static jmp_buf out;\n'
                      'zx_value inner(void) { int v = setjmp(out);\n'
                      '  return zxv_number(v ? v : middle(&out)); }\n'
                      'static void leave(void) { longjmp(out, 7); }\n'
                      'zx_value back(void) { int v = setjmp(out);\n'
                      '  return zxv_number(v ? v : through(leave)); }\n'}, ["deep"])
    ziran(crossing, "build", "crossing.ts", "-o", str(app / "crossing.zx"), cache=cache)
    for name, ok in (("inner", True), ("back", False)):
        (app / f"{name}.ts").write_text(
            'import { print } from "ziran";\n'
            f'import {{ {name} }} from "./crossing.zx";\n'
            f"export function main() {{ print(({name} as any)(), ({name} as any)()); }}\n")
        ziran(app, "build", f"{name}.ts", "-o", f"{name}.zx", cache=cache)
        output = ziran(app, "run", f"{name}.zx", cache=cache, ok=ok)
        assert (output.split() == ["6", "6"] if ok else
                "longjmp cannot cross a file of another package" in output), output
    print("PASS a jump leaves another package's files or is refused by name")

    # A library names methods that the app does not, some only while it runs.
    inner = package(work, "inner", {"inner.ts":
        'export function use(value: any, name: string, argument: any): any {\n'
        '  return value[name](argument);\n}\n'})
    ziran(inner, "build", "inner.ts", "-o", str(app / "inner.zx"), cache=cache)
    outer = package(work, "outer", {"outer.ts":
        'import { use } from "../app/inner.zx";\n'
        'export const early: string[] = "a,b".split(",");\n'
        'export function trim(text: any): any { return (use as any)(text, "trim"); }\n'})
    ziran(outer, "build", "outer.ts", "-o", str(app / "outer.zx"), cache=cache)
    (app / "names.ts").write_text(
        'import { trim, early } from "./outer.zx";\nimport { print } from "ziran";\n'
        'export function main() { print((trim as any)(" x "), early.length, "Y".toLowerCase()); }\n')
    ziran(app, "build", "names.ts", "-o", "names.zx", cache=cache)
    assert ziran(app, "run", "names.zx", cache=cache).split() == ["x", "2", "y"]
    lists = [[m["id"] for m in modules(app / f"{name}.zx", cache)["modules"]
              if m["id"].startswith("package://ziran/methods")]
             for name in ("inner", "outer", "names")]
    assert lists == [["package://ziran/methods"]] * 2 + [[]], lists
    print("PASS an app registers the methods its packages use")

    # What starts the language's operators, and a library's variable that a shared file
    # reads, belong to each image. Neither makes the shared file differ.
    first = package(work, "first", {"first.ts":
        'export const first = (value: any): any => value;\n'})
    adds = package(work, "adds", {"adds.ts":
        'import { first } from "test/first/first.ts";\n'
        'export const early: any = (first as any)({ valueOf: () => 3 }) + 1;\n'
        'export function adds(a: any, b: any): any { return (first as any)(a) + b; }\n'
        'export function read(text: string): any { return JSON.parse(text); }\n'}, ["first"])
    reads = package(work, "reads", {"reads.ts":
        'export function read(text: string): any { return JSON.parse(text); }\n'})
    for folder in (first, adds, reads):
        ziran(folder, "build", f"{folder.name}.ts", "-o", str(app / f"{folder.name}.zx"),
              cache=cache)
    name = "package://test/first/first.ts"
    # Only the package's own entry carries the types of its exports.
    assert copy_of(app / "first.zx", name, cache)[2] == copy_of(app / "adds.zx", name, cache)[2]
    for order in itertools.permutations(("first", "adds", "reads")):
        (app / "operators.ts").write_text(
            'import { print } from "ziran";\n' +
            "".join(f'import * as {name} from "./{name}.zx";\n' for name in order) +
            'export function main() {\n'
            '  const { early, adds: add, read } = adds as any;\n'
            '  print(early, add({ valueOf: () => 4 }, "5"), add(2n, 3n),\n'
            '        read("[6]")[0], (reads as any).read("7"), (first as any).first(8));\n}\n')
        ziran(app, "build", "operators.ts", "-o", "operators.zx", cache=cache)
        output = ziran(app, "run", "operators.zx", cache=cache).split()
        assert output == ["4", "45", "5", "6", "7", "8"], output
    print("PASS operators start and a library's variable is read beside any other file")

    # The app's own JSON comes from the SDK as source, the library's as a copy.
    library = package(work, "text", {"text.ts":
        'export const early: string = JSON.stringify({ a: 1 });\n'
        'export function parse(text: string): any { return JSON.parse(text); }\n'
        'export const json: any = JSON;\n'})
    ziran(library, "build", "text.ts", "-o", str(app / "text.zx"), cache=cache)
    program = (
        'import * as text from "./text.zx";\nimport { print } from "ziran";\n'
        'const early = JSON.stringify([2]);\n'
        'function failure(run: () => any): boolean {\n'
        '  try { run(); } catch (error) { return error instanceof SyntaxError; }\n'
        '  return false;\n}\n'
        'export function main() {\n'
        '  const t = text as any;\n'
        '  print(early, t.early, t.parse("[3]")[0], t.json === JSON,\n'
        '        t.json.parse === JSON.parse, t.json[Symbol.toStringTag],\n'
        '        failure(() => t.parse("{")), failure(() => JSON.parse("{")));\n}\n')
    (app / "json.ts").write_text(program)
    ziran(app, "build", "json.ts", "-o", "json.zx", cache=cache)
    found = [m["id"] for m in modules(app / "json.zx", cache)["modules"]]
    assert found.count("package://ziran/javascript/json.c") == 1, found
    output = ziran(app, "run", "json.zx", cache=cache).split()
    assert output == ['[2]', '{"a":1}', '3', 'true', 'true', 'JSON', 'true', 'true'], output
    print("PASS the SDK's JSON replaces the copy in a package before it is needed")

    # The source wins over a copy only where every export the image uses still fits.
    late = package(work, "late", {"late.ts":
        'import { next } from "test/shared/shared.c";\n'
        'import { state } from "../app/state.zx";\n'
        'export function late(): any { return [(next as any)(), (state as any)()]; }\n'},
        ["shared"])
    ziran(late, "build", "late.ts", "-o", "late.zx", cache=cache)
    for text, problem in (
            (counter.replace("next(void)", "following(void)") +
             "zx_value next(zx_value step) { return step; }\n",
             "next takes another number of arguments here; update the package"),
            (counter.replace("next(void)", "following(void)"), "next")):
        (work / "shared/shared.c").write_text(text)
        refused = ziran(late, "build", "late.ts", "-o", "late.zx", cache=cache, ok=False)
        assert problem in refused, refused
    (work / "shared/shared.c").write_text(counter)
    print("PASS an outdated copy is refused by name")

    # Two images with different copies and no source for either name both.
    (work / "shared/shared.c").write_text(counter.replace("++count", "count += 2"))
    ziran(plain, "build", "plain.ts", "-o", str(app / "newer.zx"), cache=cache)
    (app / "both.ts").write_text(
        'import { state } from "./state.zx";\nimport { plain } from "./newer.zx";\n'
        "export function main() { return [state, plain]; }\n")
    refused = ziran(app, "build", "both.ts", "-o", "both.zx", cache=cache, ok=False)
    for part in (shared, "newer.zx", "state.zx", "update both packages"):
        assert part in refused, refused
    print("PASS two versions of a shared file are refused by name")

    # Every entry of a package, and every package that uses one, shares its files.
    # The app's own files never count as part of a package.
    family = work / "family"
    family.mkdir()
    (family / "zx-package.json").write_text(json.dumps({
        "format": 1, "name": "test/family", "entries": {
            name: {"source": f"{name}.ts", "kind": "library"} for name in ("one", "two")}}))
    (family / "core.c").write_text(counter + 'static int fails(void) { errno = 4; return errno; }\n'
                                   'zx_value error(void) { return zxv_number(fails()); }\n')
    (family / "base.ts").write_text(
        'import { next } from "./core.c";\nexport class Base {}\n'
        "export function step(): any { return JSON.parse(JSON.stringify((next as any)())); }\n")
    (family / "one.ts").write_text(
        'import { step } from "./base";\nexport { Base } from "./base";\n'
        "export function one(): any { return step(); }\n")
    (family / "two.ts").write_text(
        'import { Base, step } from "./base";\nimport { error } from "./core.c";\n'
        "export function two(): any { return step(); }\n"
        "export function wrong(): any { return (error as any)(); }\n"
        "export function known(value: any): boolean { return value instanceof Base; }\n")
    user = package(work, "user", {"user.ts":
        'import { one, Base } from "test/family/one";\n'
        "export function user(): any { return one(); }\n"
        "export function fresh(): any { return new Base(); }\n"}, ["family"])
    members = work / "members"
    members.mkdir()
    for source, name in ((family / "one.ts", "one"), (family / "two.ts", "two"),
                         (user / "user.ts", "user")):
        ziran(source.parent, "build", source.name, "-o", str(members / f"{name}.zx"),
              cache=cache)
    for name in ("one", "two", "user"):
        found = [m["id"] for m in modules(members / f"{name}.zx", cache)["modules"]]
        assert "package://test/family/core.c" in found, found
        assert "package://test/family/base.ts" in found, found
    # The app's use of JSON loads the SDK's copy between two images that hold one.
    (members / "base.ts").write_text(
        "export function own(): string { return JSON.parse('\"own\"'); }\n")
    lines = {"one": 'import { one, Base } from "./one.zx";\n',
             "two": 'import { two, known } from "./two.zx";\n',
             "user": 'import { user, fresh } from "./user.zx";\n'}
    own = 'import { own } from "./base";\n'
    body = ('import { print } from "ziran";\n'
            "export function main() {\n"
            "  print((one as any)(), (two as any)(), (user as any)(),\n"
            "        (known as any)(new (Base as any)()), (known as any)((fresh as any)()), own());\n}\n")
    for order in itertools.permutations(lines):
        first, *rest = (lines[name] for name in order)
        (members / "main.ts").write_text(first + own + "".join(rest) + body)
        ziran(members, "build", "main.ts", "-o", "main.zx", cache=cache)
        found = [m["id"] for m in modules(members / "main.zx", cache)["modules"]]
        assert found.count("package://test/family/core.c") == 1, found
        assert [m for m in found if "family" not in m and "user" not in m and
                m.startswith("package://test")] == [], found
        output = ziran(members, "run", "main.zx", cache=cache).split()
        assert output == ["1", "2", "3", "true", "true", "own"], (order, output)
    print("PASS a package's entries and its users share one copy in every import order")

    # One package linked as source, beside an installed one that holds a copy of it.
    # The app reaches the linked files by package name and by path.
    linked = work / "linked"
    linked.mkdir()
    shutil.copytree(family, linked / "packages/family")
    (linked / "ziran.toml").write_text(
        '[app]\nid = "test/linked"\nsource = "main.ts"\n[dependencies]\n'
        '"test/family" = "latest"\n')
    (linked / "modules").mkdir()
    lock = json.dumps({"format": 3, "dependencies": {"test/family": "latest"}, "packages": {
        "test/family": {"commit": "1" * 40, "entries": {
            name: {"file": f"{name}.zx"} for name in ("one", "two")},
            "manifest_sha256": "0" * 64, "files": {}}}}).encode()
    (linked / "ziran.lock").write_bytes(lock)
    (linked / "modules/.ziran-installed").write_text(hashlib.sha256(
        b"modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n" + lock).hexdigest())
    ziran(linked, "link", "test/family", "packages/family", cache=cache)
    shutil.copy(members / "user.zx", linked / "user.zx")
    lines = {"name": 'import { one, Base } from "test/family/one";\n',
             "path": 'import { two, known } from "./packages/family/two";\n',
             "user": 'import { user, fresh } from "./user.zx";\n'}
    for order in itertools.permutations(lines):
        (linked / "main.ts").write_text(
            "".join(lines[name] for name in order) + body.replace("own()", '"own"'))
        ziran(linked, "build", "main.ts", "-o", "main.zx", cache=cache)
        found = [m["id"] for m in modules(linked / "main.zx", cache)["modules"]]
        assert sum(m.endswith("core.c") for m in found) == 1, found
        output = ziran(linked, "run", "main.zx", cache=cache).split()
        assert output[:6] == ["1", "2", "3", "true", "true", "own"], (order, output)
    print("PASS a linked package replaces the copy an installed one holds")

    # A project resolves its own imports through its lock; the standard library
    # a language brings along belongs to the SDK and needs no declaration.
    project = work / "my project"
    project.mkdir()
    (project / "ziran.toml").write_text('[app]\nid = "test/project"\nsource = "main.py"\n[dependencies]\n')
    lock = json.dumps({"format": 3, "dependencies": {}, "packages": {}}).encode()
    (project / "ziran.lock").write_bytes(lock)
    (project / "modules").mkdir()
    (project / "modules/.ziran-installed").write_text(hashlib.sha256(
        b"modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n" + lock).hexdigest())
    (project / "main.py").write_text(
        "import csv\nimport io\nimport json\nimport pathlib\nimport re\n"
        'print(next(csv.reader(["a,b"]))[1], io.StringIO("x").read(), json.loads("[4]")[0],\n'
        '      pathlib.PurePosixPath("/a/b.txt").stem, re.sub("a", "o", "cat"))\n')
    ziran(project, "build", "main.py", "-o", "main.zx", cache=cache)
    assert ziran(project, "run", "main.zx", cache=cache).split() == ["b", "x", "4", "b", "cot"]
    # Neither a folder nor a link of the same name takes part in that rule.
    fake = project / "modules/python-csv"
    fake.mkdir(parents=True)
    (fake / "zx-package.json").write_text((SDK / "modules/python-csv/zx-package.json").read_text())
    (fake / "own.c").write_text(HEADER + 'zx_value own(void) {\n'
                                '  return zxv_import("ziran/text/casing.c", "uppercase"); }\n')
    (project / "own.ts").write_text('import { print } from "ziran";\n'
                                    'import { own } from "./modules/python-csv/own.c";\n'
                                    'export function main() { print(typeof own()); }\n')
    refused = ziran(project, "build", "own.ts", "-o", "own.zx", cache=cache, ok=False)
    assert "unmapped import ziran/text/casing.c" in refused, refused
    print("PASS Python's standard library needs no declared package")
    shutil.rmtree(cache, ignore_errors=True)
