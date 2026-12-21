#!/usr/bin/env python3
"""Verify non-Lua execution and explicit rejection after runtime extraction."""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args, ok=True):
    result = subprocess.run(list(map(str, args)), cwd=ROOT, text=True,
                            env={**os.environ, "ZIRAN_ROOT": str(ROOT)},
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if ok and result.returncode:
        raise AssertionError(result.stdout + result.stderr)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-dir', type=Path, required=True)
    args = parser.parse_args()
    build = args.build_dir.resolve()
    compiler, runner = build / 'ziran-compile', build / 'ziran-run'
    symbols = run('nm', '-g', build / 'libzx.a').stdout
    assert not re.search(r'\b(?:zx_)?lua\w*\b', symbols, re.I), symbols
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        source, image = folder / 'probe.c', folder / 'probe.zx'
        source.write_text('#include <ziran_value.h>\n'
                          'static zx_value probe(zx_value ignored, zx_value args) { double x = zxv_as_number(zxv_get(args, zxv_number(0))); return zxv_number(x * 2); }\n'
                          'static void zx_module_init(void) { zx_value inputs = zxv_array(); zxv_set(inputs, zxv_number(0), zxv_number(21)); if (zxv_as_number(probe(zxv_undefined(), inputs)) != 42) { zxv_throw(zxv_string("bad arithmetic")); } zxv_export("probe", zxv_bind(probe, zxv_undefined())); }\n')
        run(compiler, 'encode', source, '-o', image)
        result = run(runner, '--call', 'probe', '[21]', image)
        assert result.stdout.strip() == '42', result.stdout
        executable = folder / 'probe'
        run(compiler, 'build', source, '--target', 'native', '-o', executable)
        run(executable)
        lua = folder / 'probe.lua'
        lua.write_text('return 42\n')
        result = run(compiler, 'encode', lua, '-o', image, ok=False)
        assert result.returncode and 'CompatibilityModuleUnavailable: Lua support lives in ziran/lua' in result.stderr, result.stderr
        source.write_text('#include <ziran_value.h>\n'
                          'static void zx_module_init(void) { zxv_export("missing", zxv_native("lua.open")); }\n')
        run(compiler, 'encode', source, '-o', image)
        result = run(runner, image, ok=False)
        assert result.returncode and 'CompatibilityModuleUnavailable: Lua support lives in ziran/lua' in result.stderr, result.stderr
    print('PASS: non-Lua interpreter/native arithmetic, Lua source/image rejection, archive symbols')


if __name__ == '__main__':
    main()
