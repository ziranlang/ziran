#!/usr/bin/env python3
"""Lua programs in their own package: the ziran/lua libraries bring the native
provider their manifest declares, and a program's own native calls do not.
Every program runs as an image and as a native executable.

Use the already-built compiler named by ZIRAN_COMPILER, or build/ziran-compile.
"""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(os.environ.get('ZIRAN_ROOT', Path(__file__).resolve().parents[2]))
COMPILER = Path(os.environ.get('ZIRAN_COMPILER', ROOT / 'build/ziran-compile'))
MISSING = 'native module host is missing from the project packages'

FILES = {
    'dep.lua': 'return {value = function() return 7 end}\n',
    'helper.c': '''#include <zx.h>
static zx_value home(zx_value x) {
  (void)x;
  return zxv_call1(zxv_native("host.getenv"), zxv_string("HOME"));
}
static void zx_module_init(void) { zxv_export("home", zxv_callback(home)); }
''',
}
# name: source, output (None: the provider must be reported missing), native names
CASES = {
    'print': ('print("plain")', 'plain\n', False),
    'require': ('print(require("dep").value())', '7\n', False),
    # Scalar os.time uses the clock intrinsic. Local date conversion needs the host.
    'clock': ('print(os.time() > 0)', 'true\n', False),
    'localdate': ('print(os.date("*t").year > 1970)', 'true\n', True),
    'environment': ('print(os.getenv("LUA_PROVIDER_PROBE"))', 'found\n', True),
    'file': ('local f = io.open("dep.lua") print(f:read("*l") ~= nil) f:close()', 'true\n', True),
    'loader': ('print((pcall(require, "absent")))', 'false\n', True),
    'own': ('print(require("helper").home(1))', None, True),
    'own-and-os': ('print(os.time() > 0, require("helper").home(1))', None, True),
}


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='lua-provider-', dir=cache) as temporary:
        project = Path(temporary)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), LUA_PROVIDER_PROBE='found')
        (project / 'ziran.toml').write_text('[dependencies]\n')
        for name, text in FILES.items():
            (project / name).write_text(text)

        def run(*args):
            return subprocess.run([str(COMPILER), *args], cwd=project, env=env,
                                  capture_output=True, text=True, timeout=120)

        update = run('update')
        assert not update.returncode, update.stderr
        for name, (source, expected, native) in CASES.items():
            (project / (name + '.lua')).write_text(source + '\n')
            result = run('run', name + '.lua')
            if expected is None:
                assert result.returncode and MISSING in result.stderr, (name, result)
            else:
                assert not result.returncode and result.stdout == expected, (name, result)
            native_build = run('build', name + '.lua', '--target', 'native', '-o',
                               str(project / name))
            if expected is None:
                assert native_build.returncode and MISSING in native_build.stderr, (name, native_build)
            else:
                assert not native_build.returncode, (name, native_build.stderr)
                result = subprocess.run([str(project / name)], cwd=project, env=env,
                                        capture_output=True, text=True, timeout=60)
                assert not result.returncode and result.stdout == expected, (name, result)
            image = run('build', name + '.lua', '-o', name + '.zx')
            assert not image.returncode, (name, image.stderr)
            bindings = run('inspect', name + '.zx').stdout
            assert ('"host.' in bindings) == native, (name, 'host natives in the image')
    print(f'Lua package provider: {len(CASES)} programs')


if __name__ == '__main__':
    main()
