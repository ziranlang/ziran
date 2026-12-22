#!/usr/bin/env python3
"""Compare Lua's number text with C's "%.14g".

One Lua program prints numbers in hexadecimal and as tostring and `..` write
them: every power of two, random bits at every exponent, everyday sizes,
integers near 2^53, and fifteen digits that end in 5, which lie halfway
between two texts. Python's own "%.14g" gives the expected text.
"""

import os
from pathlib import Path
import tempfile

from lua_programs import Program, build_all, outputs
from lua_base_differential import tools

ROOT = Path(__file__).resolve().parents[2]

LUA = r'''
local seed = 20261222
local function r() seed = (seed * 48271) % 2147483647; return seed end
local function show(x) print(string.format("%a", x) .. " " .. tostring(x) .. " " .. (x .. "")) end
local function both(x) if x < math.huge then show(x); show(-x) end end
both(0)
print("nan " .. tostring(0/0):gsub("^-", ""))
print("inf " .. tostring(1/0) .. " " .. tostring(-1/0))
for e = -1074, 1023 do both(math.ldexp(1, e)); both(math.ldexp(1 + r() / 2147483648, e)) end
for e = 44, 60 do local p = math.ldexp(1, e); for d = -4, 4 do both(p + d) end end
-- Any bits: 52 of them and any exponent.
for i = 1, 400 do both(math.ldexp(1 + r() / 2147483648 + r() / 4611686018427387904, r() % 2098 - 1074)) end
-- Everyday sizes.
for i = 1, 400 do both((r() + r() / 2147483647) / 10 ^ (r() % 16)); both(math.floor(r() / 1000) / 10 ^ (r() % 7)) end
-- Fifteen digits that end in 5, the halfway cases, at every size.
for i = 1, 400 do
  local n = (10000000000000 + (r() * 2147483647 + r()) % 90000000000000) * 10 + 5
  local e = r() % 600 - 300
  both(e < 0 and n / 10 ^ -e or n * 10 ^ e); both(n / 10 ^ (r() % 20)); both(tonumber(string.format("%d5e%d", (n - 5) / 10, r() % 30 - 15)))
end
for e = -8, 24 do for d = -3, 3 do both(10 ^ e * (1 + d * 2.3e-16)); both(9.9999999999999 * 10 ^ e); both(9.99999999999995 * 10 ^ e); both(9.99999999999994 * 10 ^ e) end end
'''


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        compiler, runner = tools()
        env = dict(os.environ, TMPDIR=directory, ZIRAN_ROOT=str(ROOT), LC_ALL="C")
        (work / "numbers.lua").write_text(LUA)
        program = Program("lua-numbers", work / "numbers.lua", work)
        build_all(compiler, env, [program])
        for label, text in outputs(program, runner, env).items():
            lines = text.splitlines()
            special = [line for line in lines if not line.lstrip("-").startswith("0x")]
            assert special == ["nan nan", "inf inf -inf"], (label, special[:5])
            for line in lines:
                if line in special:
                    continue
                bits, *texts = line.split(" ")
                expected = "%.14g" % float.fromhex(bits)
                assert texts == [expected, expected], (label, bits, texts, expected)
    print(f"PASS Lua number text: {len(lines) - 2} numbers on interpreter and native")


if __name__ == "__main__":
    main()
