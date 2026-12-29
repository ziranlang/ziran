#!/usr/bin/env python3
"""Unused C exports cannot retain their private literal bytes in any frontend."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
DEAD = "UNREACHABLE_LITERAL_DATA_" + "only the unused export reads this;" * 128
LIBRARY = r'''
#include <zx.h>
#include <string.h>
#include <wchar.h>
static const char *initialized[] = {"init-data"};
static zx_value answer(zx_value ignored) {
  const char *shared = "SHARED_LIVE_DATA";
  const char *bytes = "a\0b";
  const wchar_t *wide = L"AZ";
  return zxv_number(strlen(shared) + initialized[0][0] + bytes[2] + wide[1]);
}
static zx_value dead(zx_value index) {
  const char *text = "DEAD_LITERAL";
  return zxv_number(text[(unsigned)zxv_as_number(index)]);
}
static zx_value shared_unused(zx_value index) {
  const char *text = "SHARED_LIVE_DATA";
  return zxv_number(text[(unsigned)zxv_as_number(index)]);
}
static zx_value initializer_unused(zx_value index) {
  const char *text = "init-data";
  return zxv_number(text[(unsigned)zxv_as_number(index)]);
}
static void zx_module_init(void) {
  zxv_export("answer", zxv_callback(answer));
  zxv_export("dead", zxv_callback(dead));
  zxv_export("sharedUnused", zxv_callback(shared_unused));
  zxv_export("initializerUnused", zxv_callback(initializer_unused));
}
'''.replace("DEAD_LITERAL", DEAD)
CONSUMERS = {
    "ts": 'import {answer} from "./library.c"; import {print} from "ziran"; '
          'export function main() { print(answer(0)); }',
    "js": 'import {answer} from "./library.c"; import {print} from "ziran"; '
          'export function main() { print(answer(0)); }',
    "lua": 'local lib=require("./answer.ts"); print(lib.default(0))',
    "lua-namespace": 'local lib=require("./library.c"); local alias=lib; print(alias.answer(0))',
    "c": '#include <zx.h>\nint main(void) { zxv_print(zxv_invoke('
         'zxv_import("./library.c", "answer"), zxv_number(0))); return 0; }',
}


def main():
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=180)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        library = work / "library.c"
        library.write_text(LIBRARY)
        (work / "answer.ts").write_text('import {answer} from "./library.c"; export default answer;\n')
        image = ROOT / "build/c-literal-library.zx"
        run(ROOT / "build/ziran-compile", "encode", library, "--sdk-from", ROOT, "-o", image)
        # Publishing the C module itself must keep its complete public API.
        assert DEAD.encode() in image.read_bytes()
        # The stdio shortcut creates a script with an implicit print import.
        source = work / "hello.c"
        source.write_text('#include <stdio.h>\nint main(void) { puts("Hello, world!"); return 0; }\n')
        image = work / "hello.zx"
        run(ROOT / "build/ziran-compile", "build", source, "--target", "zx", "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        assert run(ROOT / "build/ziran-run", image) == b"Hello, world!\n"
        print("PASS implicit print import for C stdio", flush=True)

        # A C entry also needs script globals when discovery reaches this
        # TypeScript dependency. Exercise both an import and a global name.
        (work / "late.ts").write_text('import {print} from "ziran"; '
                                      'export function answer(n: number) { '
                                      'print(String(n + 1)); return n + 2; }')
        source = work / "late.c"
        source.write_text('#include <zx.h>\nint main(void) { zxv_print(zxv_invoke('
                          'zxv_import("./late.ts", "answer"), zxv_number(40))); return 0; }')
        image = work / "late.zx"
        run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        assert run(ROOT / "build/ziran-run", image) == b"41\n42\n"
        print("PASS C entry importing TypeScript globals", flush=True)

        # Span multiple relocation blocks with live strings, object keys and
        # a method name while dropping the unused C exports from the pool.
        words = [f"word{i}" for i in range(300)]
        source = work / "many.ts"
        source.write_text('import {answer} from "./library.c"; import {print} from "ziran"; '
                          'export function main() { const values = ' + json.dumps(words) +
                          '; const info = {head:"prefix", tail:"end"}; '
                          'print(info.head + values.join("|") + info.tail); print(answer(0)); }')
        image = work / "many.zx"
        run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        assert DEAD.encode() not in image.read_bytes()
        expected = ("prefix" + "|".join(words) + "end\n309\n").encode()
        assert run(ROOT / "build/ziran-run", image) == expected
        print("PASS linking 300 strings across relocation blocks", flush=True)

        for language, text in CONSUMERS.items():
            source = work / ("main." + language.split("-")[0])
            source.write_text(text + "\n")
            image = ROOT / "build" / f"c-literal-{language}.zx"
            run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
            run(ROOT / "spec/zx-spec/build/zx01-check", image)
            graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
            names = {function["name"] for function in graph["functions"]}
            if language == "lua-namespace":
                # An aliased namespace remains complete until escape analysis
                # proves its unused fields unobservable.
                assert {"dead", "shared_unused", "initializer_unused"} <= names, names
                assert DEAD.encode() in image.read_bytes()
            else:
                assert not {"dead", "shared_unused", "initializer_unused"} & names, names
                assert DEAD.encode() not in image.read_bytes(), (language, "dead function's bytes retained")
            assert run(ROOT / "build/ziran-run", image) == b"309\n", language
            native = image.with_suffix(".native")
            run(ROOT / "build/ziran-compile", "build", image, "--target", "native", "-o", native)
            assert run(native) == b"309\n", language
            print(f"PASS {language}: {image.stat().st_size} bytes; only reachable data, shared/static/NUL/wide data preserved; saved/native", flush=True)


if __name__ == "__main__":
    main()
