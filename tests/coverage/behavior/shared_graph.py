#!/usr/bin/env python3
"""Compose shared graphs after changing unrelated text pools and import order."""

from contextlib import contextmanager
import json
import os
from pathlib import Path
import subprocess
import shutil
import tempfile

ROOT = Path(__file__).resolve().parents[3]
COMPILER = ROOT / "build/ziran-compile"
RUNNER = ROOT / "build/ziran-run"
ENV = {**os.environ, "ZIRAN_ROOT": str(ROOT), "MAKEFLAGS": "-j1"}


def run(*args):
    return subprocess.check_output(args, cwd=ROOT, env=ENV, text=True, timeout=90)


def build(source, image):
    run(COMPILER, "build", source, "--target", "zx", "-o", image)


def metadata(image, module):
    graph = json.loads(run(COMPILER, "inspect", image, "--graph"))
    owner = next(i for i, m in enumerate(graph["modules"])
                 if Path(m["id"]).name == module)
    return [{k: v for k, v in f.items() if k not in ("module", "offset", "size")}
            for f in graph["functionTable"] if f["module"] == owner]


def same_metadata(image, module, expected):
    actual = metadata(image, module)
    changes = [(a["name"], {k: (v, b[k]) for k, v in a.items() if v != b[k]})
               for a, b in zip(expected, actual) if a != b]
    assert actual == expected, (module, changes)


@contextmanager
def scratch():
    work = Path(tempfile.mkdtemp(prefix="ziran-shared-graph-"))
    try:
        yield work
    except Exception:
        print(f"Retained failed graph probe: {work}", flush=True)
        raise
    else:
        shutil.rmtree(work)


def static_storage(work):
    case = work / "storage"
    case.mkdir()
    # The same C unit can be linked with only its integer export or with
    # late references to an initialized pointer or a callback's local state.
    core = case / "core.c"
    core.write_text("""#include <stdint.h>
#include <stdlib.h>
static int cells[] = {11, 42};
static const char *label = "ZX";
static int remember(int save) {
    static int *previous;
    if (save) {
        previous = cells + 1;
    }
    return *previous;
}
int integers(void) {
    uintptr_t bits = (uintptr_t)&cells[1];
    return *(int *)bits + cells[0];
}
int character(void) { return label[1]; }
int callback(void) {
    int (*call)(int) = remember;
    int before = call(1);
    cells[1]++;
    return before + call(0);
}
""")
    library = case / "core.zx"
    build(core, library)
    assert any(f["name"] == "__c_block_new" for f in metadata(library, core.name))
    for name, expected in [("integers", "53"), ("character", "88"), ("callback", "85")]:
        entry = case / (name + ".ts")
        entry.write_text('import {print} from "ziran";\n'
                         f'import {{{name}}} from "./core.c";\n'
                         f'export function main() {{print({name}());}}\n')
        image = entry.with_suffix(".zx")
        build(entry, image)
        assert run(RUNNER, image) == expected + "\n", name
        # No other operation in these fixtures needs a tagged allocation.
        tagged = any(f["name"] == "__c_block_new" for f in metadata(image, core.name))
        assert tagged == (name != "integers"), name

    # Only the other unit takes the address of the shared pointer. Its
    # defining module may already have been visited when the reference wins.
    (case / "owner.c").write_text("int *shared; int cells[] = {4, 9};\n"
                                 "int peek(void) { return cells[1]; }\n")
    (case / "writer.c").write_text("extern int *shared; extern int cells[];\n"
                                  "int update(void) { shared = &cells[1]; "
                                  "*shared += 7; return *shared; }\n")
    imports = ['import {peek} from "./owner.c";', 'import {update} from "./writer.c";']
    for index, order in enumerate([imports, list(reversed(imports))]):
        entry = case / f"shared{index}.ts"
        entry.write_text('import {print} from "ziran";\n' + "\n".join(order) +
                         '\nexport function main() {print(peek()); print(update()); print(peek());}\n')
        image = entry.with_suffix(".zx")
        build(entry, image)
        assert run(RUNNER, image) == "9\n16\n16\n", order
        assert any(f["name"] == "__c_block_new" for f in metadata(image, "owner.c"))
    print("PASS live C storage across exports, callbacks and translation units")


def main():
    subprocess.run(["make", "-s", "-j1", "build/ziran-compile", "build/ziran-run"],
                   cwd=ROOT, env=ENV, check=True)
    with scratch() as work:
        static_storage(work)
        keys = 193
        repetitions = 2
        text = "context-independent C99 words"
        for language in ["ts", "c"]:
            case = work / language
            case.mkdir()
            core = case / ("core." + language)
            if language == "ts":
                body = "".join(f'total += values["field{i}"];\n'
                               for _ in range(repetitions) for i in range(keys))
                core.write_text("export function checksum(values: Record<string, number>, "
                                "seed: number): number {let total = seed;\n" + body +
                                "return total;}\n")
                args = "values: Record<string, number>, seed: number"
                call_args = "values, seed"
                values = ",".join(f'field{i}: {i + 1}' for i in range(keys))
                setup = (f"const values: Record<string, number> = {{{values}}};\n"
                         "let reads = 0; Object.defineProperty(values, 'field0', "
                         "{get() {return ++reads;}});\n")
                calls = "checksum(values, 2) + left(values, 3) + right(values, 4)"
                count = repetitions * 3
                expected = str(3 * repetitions * sum(range(2, keys + 1)) +
                               count * (count + 1) // 2 + 9) + f"\n{count}\n"
                after = "print(reads);"
            else:
                body = "".join(f"total += text[{i % len(text)}];\n" for i in range(160))
                core.write_text(f'static const char text[] = "{text}";\n'
                                "int checksum(int seed) {int total = seed;\n" + body +
                                "return total;}\n")
                args = "seed: number"
                call_args = "seed"
                setup = ""
                calls = "checksum(2) + left(3) + right(4)"
                expected = str(3 * sum(ord(text[i % len(text)]) for i in range(160)) + 9) + "\n"
                after = ""
            words = [f"unrelated-text-{i}" for i in range(149)]
            padding = sum(map(len, words))
            (case / "padding.ts").write_text(
                "export function padding(): number {let size = 0; for (const word of " +
                json.dumps(words) + ") size += word.length; return size;}\n")
            for side, order in [("left", True), ("right", False)]:
                imports = ['import {checksum} from "./core.' + language + '";',
                           'import {padding} from "./padding";']
                if order:
                    imports.reverse()
                (case / (side + ".ts")).write_text(
                    "\n".join(imports) + f"\nexport function {side}({args}): number " +
                    f"{{return checksum({call_args}) + padding() - {padding};}}\n")
            build(core, case / "core.zx")
            expected_metadata = metadata(case / "core.zx", core.name)
            for side in ["right", "left"]:
                image = case / (side + ".zx")
                build(case / (side + ".ts"), image)
                same_metadata(image, core.name, expected_metadata)
            imports = ['import {checksum} from "./core.zx";',
                       'import {left} from "./left.zx";',
                       'import {right} from "./right.zx";']
            linked_metadata = None
            for index, order in enumerate([imports, list(reversed(imports))]):
                app = case / f"app{index}.ts"
                app.write_text('import {print} from "ziran";\n' + "\n".join(order) +
                               "\nexport function main() {" + setup +
                               "print(" + calls + ");" + after + "}\n")
                image = app.with_suffix(".zx")
                build(app, image)
                assert run(RUNNER, image) == expected, language
                # The reader aliases BOX/UNBOX and expands branch transfers
                # into execution IR (read01.h). Re-encoding restores typed
                # boxes, so compare import orders at the same graph stage.
                if linked_metadata is None:
                    linked_metadata = metadata(image, core.name)
                else:
                    same_metadata(image, core.name, linked_metadata)
            print(f"PASS {language} shared graph across roots, text pools and import orders")

        # Matching public signatures do not permit different function bodies.
        negative = work / "changed-body"
        negative.mkdir()
        core = negative / "core.ts"
        for name, value in [("first", 13), ("second", 14)]:
            core.write_text(f"export function value(): number {{return {value};}}\n")
            build(core, negative / (name + ".zx"))
        app = negative / "main.ts"
        app.write_text('import {value as a} from "./first.zx";\n'
                       'import {value as b} from "./second.zx";\n'
                       "export function main() {}\n")
        rejected = subprocess.run([COMPILER, "build", app, "--target", "zx", "-o",
                                   negative / "main.zx"], cwd=ROOT, env=ENV,
                                  capture_output=True, text=True, timeout=90)
        assert rejected.returncode != 0
        assert "conflicting compiled copies of a shared module" in rejected.stderr
        assert "instruction" in rejected.stderr, rejected.stderr
        print("PASS changed shared function body rejected")


if __name__ == "__main__":
    main()
