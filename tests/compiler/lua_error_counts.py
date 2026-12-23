#!/usr/bin/env python3
"""Integer diagnostics keep exact digits without retaining Lua number formatting."""
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1")


def run(*args):
    return subprocess.check_output([str(arg) for arg in args], cwd=ROOT, env=ENV, timeout=180)


def check(source, name, expected):
    image = ROOT / "build" / f"lua-error-counts-{name}.zx"
    run(ROOT / "build/ziran-compile", "encode", source, "--sdk-from", ROOT, "-o", image)
    run(ROOT / "spec/zx-spec/build/zx01-check", image)
    assert run(ROOT / "build/ziran-run", image) == expected
    native = image.with_suffix(".native")
    run(ROOT / "build/ziran-compile", "build", image, "--target", "native", "-o", native)
    assert run(native) == expected
    return json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]


def main():
    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        work = Path(directory)
        values = [0, 1, 9, 10, 99, 100, 255, 65535, 65536, 999999999,
                  1000000000, 2147483647, 2147483648, 4294967295]
        numbers = ",".join(f"{value}u" for value in values)
        texts = ",".join(json.dumps(str(value)) for value in values)
        source = work / "counts.c"
        source.write_text(f'''#include <zx.h>
#include <string.h>
#include "{os.path.relpath(ROOT / 'modules/lua/integer_format.h', work)}"
static void zx_module_init(void) {{
  const uint32_t values[] = {{{numbers}}};
  const char *const expected[] = {{{texts}}};
  for (unsigned i = 0; i < sizeof values / sizeof values[0]; i++) {{
    char text[12];
    text[11] = '!';
    unsigned length = format_unsigned(values[i], text);
    if (strcmp(text, expected[i]) || length != strlen(expected[i]) || text[11] != '!') {{
      zxv_throw(zxv_string("incorrect unsigned diagnostic digits"));
    }}
  }}
}}
''')
        graph = check(source, "u32", b"")
        assert not any("number_format.c" in module["identity"] for module in graph["modules"])

        positions = [1, 9, 10, 99, 100, 65535, 65536]
        lines = []
        for line in positions:
            lines.extend([""] * (line - 1 - len(lines)))
            lines.append(f'local function at_{line}() error("position sentinel") end')
        for line in positions:
            lines.extend([
                f"do local ok, message = pcall(at_{line})",
                f'assert(not ok and string.find(message, ":{line}: position sentinel", 1, true), message) end',
            ])

        arguments = [1, 2, 3, 4, 10, 100]
        exports = []
        lines.append('local foreign = require("./foreign.ts")')
        for count in arguments:
            params = ",".join(f"a{i}: unknown" for i in range(count - 1))
            if params:
                params += ","
            exports.append(f"export function at_{count}({params}text: string): string {{ return text; }}")
            args = ",".join(["0"] * (count - 1) + ['"\\255"'])
            lines.extend([
                f"do local ok, message = pcall(function() foreign.at_{count}({args}) end)",
                f'assert(not ok and string.find(message, "argument #{count} is not valid UTF-8 text", 1, true), message) end',
            ])
        (work / "foreign.ts").write_text("\n".join(exports))
        lines.append('print("PASS Lua error counts")')
        source = work / "main.lua"
        source.write_text("\n".join(lines) + "\n")
        check(source, "positions", b"PASS Lua error counts\n")

        image = ROOT / "build/lua-error-counts-window.zx"
        run(ROOT / "build/ziran-compile", "encode", ROOT / "examples/hello-window/main.lua",
            "--sdk-from", ROOT, "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
        assert not any("number_format.c" in module["identity"] for module in graph["modules"])
        print(f"PASS u32 boundaries, source lines, foreign argument positions; saved/native; window {image.stat().st_size} bytes")


if __name__ == "__main__":
    main()
