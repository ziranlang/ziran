#!/usr/bin/env python3
"""Check both sides of a shared table using the same saved image on two readers."""

import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LUA = r'''
local t = {10, 20, [0] = 7, ["0"] = 30, ["1"] = 40,
           ["café"] = "\195\169\000\240\159\152\128", nested = {3, length = false}}
function t.verify()
  assert(t[0] == 7 and t[1] == 11 and t[2] == 20 and t[3] == 50)
  assert(t["0"] == 31 and t["1"] == 40 and t["café"] == 42)
  assert(t.length == 0 and t.nested[1] == 9)
  t.length = nil
  t[2] = 22
  return true
end
return t
'''
TS = r'''
import table from "./table.lua";
import { change } from "./change";
import { print } from "ziran";

export function main() {
  print(table.length, table[-1], table[0], table["0"], table[1], table["1"]);
  const text: string = table["café"];
  print(text.length, text.charCodeAt(0), text.charCodeAt(1), text.charCodeAt(2));
  print(table.nested.length, "length" in table, 0 in table, 2 in table);
  change(table);
  print(table.length, table[0], table["0"], table.nested[0]);
  table.length = 0;
  print(table.length, table.verify());
  const { length } = table;
  print(length, table[1], table[2]);
  const ordinary = [4, 5];
  ordinary[0]++;
  print(ordinary.length, ordinary[0]);
}
'''
CHANGE = r'''
export function change(value: any) {
  let index = 0;
  value[index++]++;
  value["0"] += index;
  value[2] = 50;
  value["café"] = 42;
  value.nested[0] = 9;
}
'''
EXPECTED = """2 7 10 30 20 40
4 233 0 55357
false true true false
3 11 31 9
0 true
3 22 50
2 5
"""


def main():
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        env = dict(os.environ, TMPDIR=directory, ZIRAN_ROOT=str(ROOT))
        for filename, text in [("table.lua", LUA), ("main.ts", TS), ("change.ts", CHANGE)]:
            (work / filename).write_text(text)
        image = work / "interop.zx"
        native = work / "interop"
        compiler = ROOT / "build/ziran-compile"
        subprocess.run([compiler, "build", work / "main.ts", "-o", image],
                       env=env, check=True, timeout=120)
        subprocess.run([compiler, "build", image, "--target", "native", "-o", native],
                       env=env, check=True, timeout=300)
        for command in [[ROOT / "build/ziran-run", image], [native]]:
            actual = subprocess.check_output(command, text=True, env=env, timeout=30)
            if actual != EXPECTED:
                raise AssertionError(f"{command[0]} expected {EXPECTED!r}, got {actual!r}")
    print("TypeScript/Lua table interop passed on interpreter and native")


if __name__ == "__main__":
    main()
