#!/usr/bin/env python3
"""The descriptor table and the header revision must agree.

examples/core/app once failed with "ZX01 invalid table index at byte
12004": the encoder wrote a revision-1 header while still emitting the
descriptor count word, because "typed" was derived from the entry
module's exports alone while a source-compiled package module carried
the program's only typed exports. A rev-1 reader never reads the count
word, so every table after it shifted by one and the self-verify load
rejected the encoder's own bytes. These checks fail on any desync:
an image with descriptor words must declare revision 2, an image
without them must declare revision 1 and carry no table, and both must
re-read cleanly.
"""
import json
import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPILER = Path(os.environ.get("ZIRAN_TEST_COMPILER") or ROOT / "build" / "ziran-compile")

TYPED_LIB = 'export const shape = { name: "demo", version: 1 };\n'
# The entry exports nothing typed: the program's only descriptors come
# from the imported module, exactly like a source-compiled package.
TYPED_APP = ('import { shape } from "./lib";\n'
             'if (shape.version !== 1) {\n'
             '  throw new Error("bad shape");\n'
             '}\n'
             'export default null;\n')
# TypeScript now imports the typed Math compatibility module even for an
# empty entry. Use a C99 library with no exports for the descriptor-free
# program; keep the revision-1 assertion strict rather than hiding that table.
UNTYPED_APP = "static void zx_module_init(void) {}\n"


def fail(message):
    print(f"FAIL: {message}", file=sys.stderr)
    sys.exit(1)


def encode(project, entry, image):
    done = subprocess.run([str(COMPILER), "encode", entry, "-o", str(image)],
                          cwd=project, capture_output=True, text=True)
    if done.returncode:
        fail(f"encode {entry}: {done.stdout.strip()}\n{done.stderr.strip()}")
    return image.read_bytes()


def revision(data):
    magic, rev = data[:4], struct.unpack("<I", data[4:8])[0]
    if magic != b"ZX01":
        fail(f"not a ZX01 image: {magic!r}")
    return rev


def descriptors(project, image):
    done = subprocess.run([str(COMPILER), "inspect", str(image), "--graph"],
                          cwd=project, capture_output=True, text=True)
    if done.returncode:
        fail(f"inspect re-read failed: {done.stdout.strip()}\n{done.stderr.strip()}")
    return done.stdout


def check_field_flags(project):
    # A native CUI surface exposed this mismatch between declaration capture
    # and the reader. Exercise both readonly field combinations independently.
    # The optional function parameter also carries a mask word after flags;
    # graph inspection must consume it before reading the import table.
    (project / "fields.c").write_text(r'''#include <zx.h>
static void zx_module_init(void) {
  zxv_type_source("export interface Result { readonly id: number; readonly name?: string; }\n"
                  "export declare function get(id?: number): Result;\n");
  zxv_export("get", zxv_native("test.get"));
}
''')
    image = project / "fields.zx"
    data = bytearray(encode(project, "fields.c", image))
    graph = json.loads(descriptors(project, image))["graph"]
    strings = graph["text"]
    # Locate the object descriptor by its tag, interned name and field count.
    header = struct.pack("<4I", 2, strings.index("Result"), 2, strings.index("id"))
    if data.count(header) != 1:
        fail("expected one Result record descriptor")
    at = data.index(header)
    first, second = struct.unpack_from("<I8xI", data, at + 20)
    if (first, second) != (2, 3):
        fail("readonly or optional field flags lost during encoding")
    struct.pack_into("<I", data, at + 20, first | 4)
    image.write_bytes(data)
    done = subprocess.run([str(COMPILER), "inspect", str(image), "--graph"],
                          cwd=project, capture_output=True, text=True)
    if done.returncode == 0 or "made by a newer version, or damaged (field flags 0x6)" not in done.stderr:
        fail("the reader must reject reserved record field bits")


def main():
    if not COMPILER.exists():
        fail(f"missing compiler {COMPILER}; make check builds it first")
    with tempfile.TemporaryDirectory(prefix="ziran-image-tables-") as temporary:
        check_field_flags(Path(temporary))
        typed = Path(temporary) / "typed"
        typed.mkdir()
        (typed / "lib.ts").write_text(TYPED_LIB)
        (typed / "main.ts").write_text(TYPED_APP)
        data = encode(typed, "main.ts", typed / "app.zx")
        if revision(data) != 2:
            fail("an image whose imported module carries typed exports must "
                 "declare revision 2; the descriptor table would be invisible "
                 "to a rev-1 reader")
        report = descriptors(typed, typed / "app.zx")
        if '"descriptors"' not in report or '"count": 0' in report:
            fail("the typed image re-read without descriptor records")

        untyped = Path(temporary) / "untyped"
        untyped.mkdir()
        (untyped / "main.c").write_text(UNTYPED_APP)
        data = encode(untyped, "main.c", untyped / "app.zx")
        if revision(data) != 1:
            fail("an image with no descriptor words must declare revision 1; "
                 "a rev-2 header without a table misleads readers that skip "
                 "the missing count word")
        if '"descriptors"' in descriptors(untyped, untyped / "app.zx"):
            fail("the untyped image re-read reporting a descriptor table")
    print("image table alignment: typed image is rev 2 with descriptors, "
          "untyped image is rev 1 with none, both re-read cleanly")


if __name__ == "__main__":
    main()
