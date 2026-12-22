#!/usr/bin/env python3
"""One linked Lua formatter, with libc's %.14g as an independent oracle."""

import ctypes
import json
import math
import os
from pathlib import Path
import random
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    libc = ctypes.CDLL(None)
    libc.snprintf.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_char_p]
    libc.snprintf.restype = ctypes.c_int
    values = [0.0, -0.0, 1 / 3, 1e-4, 1e-5, 1e13, 1e14,
              float.fromhex("0x1p-1074"), float.fromhex("0x1.fffffffffffffp1023")]
    rng = random.Random(1485)
    while len(values) < 256:
        value = struct.unpack("<d", rng.getrandbits(64).to_bytes(8, "little"))[0]
        if math.isfinite(value):
            values.append(value)
    expected = []
    for value in values:
        buffer = ctypes.create_string_buffer(40)
        size = libc.snprintf(buffer, len(buffer), b"%.14g", ctypes.c_double(value))
        assert 0 <= size < len(buffer)
        text = buffer.value.decode("ascii")
        expected.append("\t".join([text] * 3))
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_BUILD_JOBS="1", LC_ALL="C")

    def run(*args):
        return subprocess.check_output([str(x) for x in args], cwd=ROOT, env=env, timeout=120)

    with tempfile.TemporaryDirectory(dir=os.environ.get("TMPDIR")) as directory:
        source = Path(directory) / "main.lua"
        source.write_text("local values={" + ",".join(value.hex() for value in values) + "}\n"
                          "for _,n in ipairs(values) do\n"
                          " print(tostring(n),table.concat({n}),string.sub(n,1))\nend\n")
        image = ROOT / "build/lua-number-format.zx"
        run(ROOT / "build/ziran-compile", "build", source, "-o", image)
        run(ROOT / "spec/zx-spec/build/zx01-check", image)
        actual = run(ROOT / "build/ziran-compile", "run", image).decode().splitlines()
        assert actual == expected, [(i, want, got) for i, (want, got) in
                                    enumerate(zip(expected, actual)) if want != got][:10]
        graph = json.loads(run(ROOT / "build/ziran-compile", "inspect", image, "--graph"))["graph"]
        owners = [i for i, module in enumerate(graph["modules"])
                  if module["identity"].endswith("/lua/number_format.c")]
        assert len(owners) == 1, owners
        implementations = [function for function in graph["functions"]
                           if function["name"] == "format_number" and function["size"] > 2000]
        assert len(implementations) == 1 and implementations[0]["module"] == owners[0]
    print("PASS 256 numeric vectors through base/table/string; one linked formatter")


if __name__ == "__main__":
    main()
