#!/usr/bin/env python3
"""Exercise the production LuaJIT comparison bridge with compiled Lua modules."""
import argparse
import ctypes
import json
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[4]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', required=True, type=Path)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    bridge = build / 'shovey-bridge.so'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(build),
               ZIRAN_BUILD_JOBS='1')
    subprocess.run(['make', '-j1', '-s', '-f',
                    'tests/benchmarks/applications/shovey/bridge.mk',
                    'shovey-bridge', 'BUILD_DIR=' + str(build),
                    'BRIDGE=' + str(bridge)], cwd=ROOT, env=env, check=True)
    with tempfile.TemporaryDirectory(dir=build) as temporary:
        folder = Path(temporary)
        source, image = folder / 'providers.lua', folder / 'providers.zx'
        source.write_text('SHOVEY_PROVIDERS = { value = 42, text = "hé\\0z", '
                          'echo = function(value) return value end, '
                          'increment = function(value) return value + 1 end, '
                          'callback = function(fn, ...) return (fn(...)) end, '
                          'get = function(t, k) return t[k] end, put = rawset }\n')
        subprocess.run([str(build / 'ziran-compile'), 'encode', str(source),
                        '-o', str(image)], cwd=ROOT, env=env, check=True)
        config = folder / 'launch.json'
        config.write_text(json.dumps(dict(root=str(folder), libraries=[])))
        lua = ctypes.CDLL('libluajit-5.1.so', mode=ctypes.RTLD_GLOBAL)
        lua.luaL_newstate.restype = ctypes.c_void_p
        lua.luaL_openlibs.argtypes = [ctypes.c_void_p]
        lua.luaL_loadstring.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
        lua.luaL_loadstring.restype = ctypes.c_int
        lua.lua_pcall.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int,
                                  ctypes.c_int]
        lua.lua_pcall.restype = ctypes.c_int
        lua.lua_tolstring.argtypes = [ctypes.c_void_p, ctypes.c_int,
                                      ctypes.POINTER(ctypes.c_size_t)]
        lua.lua_tolstring.restype = ctypes.c_void_p
        lua.lua_close.argtypes = [ctypes.c_void_p]
        state = lua.luaL_newstate()
        assert state
        try:
            lua.luaL_openlibs(state)
            code = f'''
local open = assert(package.loadlib({json.dumps(str(bridge))}, "luaopen_shovey"))
local p, close = open({json.dumps(str(config))}, {json.dumps(str(image))})
assert(p.value == 42 and p.increment(41) == 42)
assert(p.text == "hé\\0z" and p.echo("hé\\0z") == "hé\\0z")
local table = p.echo({{42, label = "é"}})
assert(table[1] == 42 and table.label == "é")
p.put(table, "updated", 42)
assert(p.get(table, "updated") == 42)
assert(p.callback(function(value) return value + 1 end, 41) == 42)
close()
'''
            result = lua.luaL_loadstring(state, code.encode())
            if not result:
                result = lua.lua_pcall(state, 0, 0, 0)
            if result:
                size = ctypes.c_size_t()
                pointer = lua.lua_tolstring(state, -1, ctypes.byref(size))
                raise AssertionError(ctypes.string_at(pointer, size.value).decode())
        finally:
            lua.lua_close(state)
    print('PASS: LuaJIT comparison bridge uses compiled module tables, calls, '
          'UTF-8 and binary strings, and callbacks')


if __name__ == '__main__':
    main()
