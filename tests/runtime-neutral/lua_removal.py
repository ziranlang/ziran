#!/usr/bin/env python3
"""Verify that Lua source builds into self-contained ZX01 and Linux executables."""
import argparse
from decimal import Decimal
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LUA_API = re.compile(r'\b(?:(?:lua|luaL|luaJIT|luaopen|lj)_\w+|ziran_lua_compiler_register)\b')


def run(*args, ok=True, root=ROOT, count_native=False):
    env = {**os.environ, "ZIRAN_ROOT": str(root)}
    # The full-image gate must be independent of a developer's partial profile.
    env.pop('ZIRAN_NATIVE_PROFILE', None)
    env.pop('ZIRAN_NATIVE_COUNTS', None)
    if count_native:
        env['ZIRAN_NATIVE_COUNTS'] = '1'
    result = subprocess.run(list(map(str, args)), cwd=ROOT, text=True,
                            env=env,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if ok and result.returncode:
        raise AssertionError(result.stdout + result.stderr)
    return result


def check_standalone(binary, *args, empty, expected, counts=None):
    # Do not inherit PATH, LUA_PATH, loader overrides, or a usable SDK root.
    # The compiler can use the checkout. Execution should be independent of it.
    dynamic = run('readelf', '--dynamic', binary).stdout
    assert not re.search(r'\bNEEDED\b.*\[liblua', dynamic, re.I), dynamic
    # The dynamic table also covers stripped runners. Inspect local symbols
    # where present so a statically linked interpreter cannot pass by accident.
    for flags in (('-D',), ()):
        symbols = run('nm', *flags, '--format=posix', binary).stdout
        unexpected = [line for line in symbols.splitlines() if LUA_API.match(line)]
        assert not unexpected, (binary, unexpected)
    env = {'HOME': str(empty), 'PATH': str(empty), 'ZIRAN_ROOT': str(empty)}
    if counts is not None:
        env['ZIRAN_NATIVE_COUNTS_FILE'] = str(counts)
    result = subprocess.run([binary, *args], cwd=empty, text=True, env=env,
                            capture_output=True, timeout=30)
    assert result.returncode == 0, result.stdout + result.stderr
    assert result.stdout == expected, (binary, result.stdout, result.stderr)


def check_native_entries(path, digest, details):
    # In a counting build zx_native_bind rejects even one absent native body.
    # Check the report belongs to the exact saved image, then distinguish
    # available bodies from those the program actually called.
    lines = path.read_text().splitlines()
    assert lines[:3] == ['# ziran-native-counts-v1', f'# image-sha256\t{digest}',
                         'function_id\tentries'], lines[:3]
    functions = details['functionTable']
    assert len(lines) - 3 == len(functions), (len(lines) - 3, len(functions))
    entered = []
    for index, (function, line) in enumerate(zip(functions, lines[3:])):
        identifier, calls = line.split('\t')
        assert identifier == str(index) and calls.isdecimal(), line
        if int(calls):
            entered.append(details['modules'][function['module']]['id'])
    assert any(name.endswith('.lua') for name in entered), 'no native program entry'
    assert any(name.endswith('/lua/lua.c') for name in entered), 'no native library entry'
    print(f'Native bodies: {len(functions)} linked, {len(entered)} entered '
          f'({sum(name.endswith(".lua") for name in entered)} from Lua source)')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    compiler, runner, core = (build / name for name in ('ziran-compile', 'ziran-run', 'zx-core'))
    symbols = run('nm', build / 'libzx.a').stdout
    assert not re.search(r'\b(?:zx_)?lua\w*\b', symbols, re.I), symbols
    assert not LUA_API.search(symbols), symbols
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        missing = folder / 'missing-sdk'
        missing.mkdir()
        source, image = folder / 'probe.c', folder / 'probe.zx'
        source.write_text('#include <ziran_value.h>\n'
                          'static zx_value probe(zx_value ignored, zx_value args) { double x = zxv_as_number(zxv_get(args, zxv_number(0))); return zxv_number(x * 2); }\n'
                          'static void zx_module_init(void) { zx_value inputs = zxv_array(); zxv_set(inputs, zxv_number(0), zxv_number(21)); if (zxv_as_number(probe(zxv_undefined(), inputs)) != 42) { zxv_throw(zxv_string("bad arithmetic")); } zxv_export("probe", zxv_bind(probe, zxv_undefined())); }\n')
        run(compiler, 'encode', source, '-o', image)
        c_modules = json.loads(run(compiler, 'inspect', image, '--details').stdout)['modules']
        assert not any(m['id'].endswith('.lua') or '/lua/' in m['id']
                       for m in c_modules), c_modules
        result = run(runner, '--call', 'probe', '[21]', image)
        # --call writes JSON. The host codec spells 42 as 4.2e1. Compare the
        # exact number so a quoted string or a rounded near miss still fails.
        assert json.loads(result.stdout, parse_float=Decimal) == 42, result.stdout
        executable = folder / 'probe'
        run(compiler, 'build', image, '--target', 'native', '-o', executable)
        source.unlink()
        image.unlink()
        check_standalone(executable, empty=missing, expected='')
        lua = folder / 'probe.lua'
        lua.write_text('local function counter(n) return function(x) n = n + x; return n end end\n'
                       'local f = counter(20)\n'
                       'local values = {f(1), f(0)}\n'
                       'local sum = 0; for _, n in ipairs(values) do sum = sum + n end\n'
                       'print("lua-module", sum, ("zx"):upper())\n')
        run(compiler, 'encode', lua, '-o', image)
        details = json.loads(run(compiler, 'inspect', image, '--details').stdout)
        modules = details['modules']
        assert any(m['id'].endswith('/lua/lua.c') for m in modules), modules
        assert all(not m['nativeBindings'] for m in modules), modules
        lua_text = lua.read_text()
        lua.unlink()
        expected = 'lua-module\t42\tZX\n'
        # The full runner locates optional shared libraries beside itself via
        # $ORIGIN. Exercise both runners away from the SDK's build directory.
        for tool in (core, runner):
            isolated = folder / tool.name
            shutil.copy2(tool, isolated)
            check_standalone(isolated, image, empty=missing, expected=expected)
            isolated.unlink()
        run(compiler, 'build', image, '--target', 'native', '-o', executable)
        counted, counts = folder / 'counted', folder / 'entries.tsv'
        digest = hashlib.sha256(image.read_bytes()).hexdigest()
        run(compiler, 'build', image, '--target', 'native', '-o', counted, count_native=True)
        image.unlink()
        check_standalone(executable, empty=missing, expected=expected)
        check_standalone(counted, empty=missing, expected=expected, counts=counts)
        check_native_entries(counts, digest, details)
        lua.write_text(lua_text)
        result = run(compiler, 'encode', lua, '-o', image, ok=False, root=missing)
        assert result.returncode and 'CompatibilityModuleUnavailable: Lua support lives in ziran/lua' in result.stderr, result.stderr
        source.write_text('#include <ziran_value.h>\n'
                          'static void zx_module_init(void) { zxv_export("missing", zxv_native("lua.open")); }\n')
        run(compiler, 'encode', source, '-o', image)
        result = run(runner, image, ok=False)
        assert result.returncode and 'CompatibilityModuleUnavailable: Lua support lives in ziran/lua' in result.stderr, result.stderr
    print('PASS: C arithmetic, isolated core, full runner and native execution without Lua, '
          'missing-module and legacy-native rejection, Lua-free archive')


if __name__ == '__main__':
    main()
