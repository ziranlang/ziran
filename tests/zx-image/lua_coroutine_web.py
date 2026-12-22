#!/usr/bin/env python3
"""Run Lua coroutines in a browser, as a console program and in a LOVE game.

The web build links the engine's stack switching only for programs that need
it, so this also checks that a program without coroutines stays without it."""

import os
import shutil
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COROUTINE = r"""
local log = {}
local co = coroutine.create(function(a, b)
  local c = coroutine.yield(a + b)
  local d, e = coroutine.yield(c * 2)
  error("inside " .. d .. e)
end)
local function step(...)
  local ok, value = coroutine.resume(co, ...)
  log[#log + 1] = tostring(ok) .. " " .. tostring(value) .. " " .. coroutine.status(co)
end
step(1, 2)
step(10)
step("x", "y")
step()
for value in coroutine.wrap(function() for i = 1, 3 do coroutine.yield(i) end end) do
  log[#log + 1] = value
end
print(table.concat(log, "|"))
"""
EXPECTED = ("true 3 suspended|true 20 suspended|false main.lua:6: inside xy dead"
            "|false cannot resume dead coroutine dead|1|2|3")
GAME = "function love.load() print('loaded') end\nfunction love.draw() end\n"
PROGRAMS = {
    "console": (COROUTINE, [EXPECTED]),
    "game": (COROUTINE + GAME, [EXPECTED, "loaded"]),
    "plain": ("print('hello')", ["hello"]),
    "plaingame": (GAME, ["loaded"]),
}


def build(directory, name):
    source = directory / name / "main.lua"
    source.parent.mkdir()
    source.write_text(PROGRAMS[name][0], encoding="utf-8")
    subprocess.run(
        [os.environ.get("ZIRAN_COMPILER", ROOT / "build/ziran-compile"), "build",
         source, "--target", "web", "-o", source.parent / "web/index"],
        env={**os.environ, "ZIRAN_ROOT": str(ROOT)}, check=True,
        stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True, timeout=300)


def main():
    with tempfile.TemporaryDirectory() as scratch:
        directory = Path(scratch)
        with ThreadPoolExecutor(2) as pool:
            list(pool.map(lambda name: build(directory, name), PROGRAMS))
        for name, (_, lines) in PROGRAMS.items():
            subprocess.run(
                ["node", ROOT / "tests/zx-image/lua_coroutine_web.mjs",
                 directory / name / "web", *lines],
                env={**os.environ,
                     "CHROMIUM": os.environ.get("CHROMIUM") or shutil.which("chromium")},
                check=True, timeout=60)
        # Stack switching rewrites the whole module, so it shows in the size.
        size = {name: (directory / name / "web/index.wasm").stat().st_size
                for name in ("game", "plaingame")}
        assert size["plaingame"] < size["game"], size
        assert not (directory / "plain/web/index.wasm").exists()
    print("PASS Lua coroutines in the browser, as a console program and a LOVE game")


main()
