#!/usr/bin/env python3
"""SQLite answers the same queries on Linux, Android and Windows.

Run: python3 tests/runtime/sqlite_sql.py SQLITE_DIRECTORY, a folder with the sqlite3.c and
sqlite3.h that android/build.sh unpacks. Needs the NDK, QEMU for ARM and, for Windows,
MinGW, Wine and `make build/sqlite3.dll`. Web apps have no SQLite.
"""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
QUERIES = {
    "SELECT count(*) FROM json_each('[1,2]')": '2',
    "SELECT json_extract('{\"a\":[1,{\"b\":\"x\"}]}', '$.a[1].b')": 'x',
    "SELECT json_set('{\"a\":1}', '$.b', json('[2]'))": '{"a":1,"b":[2]}',
    "SELECT json_remove('{\"a\":1,\"b\":2}', '$.a')": '{"b":2}',
    "SELECT json_group_array(value * 2) FROM json_each('[1,2]')": '[2,4]',
    "SELECT json_object('n', json_array_length('[1,2,3]'), 't', json_type('[]'))": '{"n":3,"t":"array"}',
    "SELECT json_valid('{'), '{\"k\":5}' ->> 'k'": '0|5',
    'SELECT sqrt(16), pow(2, 10), floor(2.5), round(log(100), 3)': '4.0|1024.0|2.0|2.0',
}
PROGRAM = r'''
#include <sqlite3.h>
#include <stdio.h>
int main(void) {
  static const char *queries[] = {%s};
  sqlite3 *db;
  if (sqlite3_open(":memory:", &db)) return 1;
  for (unsigned i = 0; i < sizeof queries / sizeof *queries; i++) {
    sqlite3_stmt *query;
    if (sqlite3_prepare_v2(db, queries[i], -1, &query, NULL) || sqlite3_step(query) != SQLITE_ROW) {
      printf("%%s\n", sqlite3_errmsg(db));
      continue;
    }
    for (int c = 0; c < sqlite3_column_count(query); c++)
      printf("%%s%%s", c ? "|" : "", (const char *)sqlite3_column_text(query, c));
    printf("\n");
    sqlite3_finalize(query);
  }
  return 0;
}
'''


def output(*command, **options):
    return subprocess.run([str(c) for c in command], check=True, capture_output=True, text=True, **options).stdout


def check(name, *command, **options):
    lines = output(*command, **options).splitlines()
    assert lines == list(QUERIES.values()), (name, lines)
    print('PASS SQLite on', name)


source = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory(prefix='sqlite-sql-') as temp:
    temp = Path(temp)
    program = temp / 'program.c'
    quoted = ', '.join('"%s"' % q.replace('\\', '\\\\').replace('"', '\\"') for q in QUERIES)
    program.write_text(PROGRAM % quoted)

    paths = output('sh', ROOT / 'tools/native-env', '--print-pkg-config-path').strip()
    flags = output('pkg-config', '--cflags', '--libs', 'sqlite3', env={**os.environ, 'PKG_CONFIG_PATH': paths}).split()
    libraries = [f'-Wl,-rpath,{flag[2:]}' for flag in flags if flag.startswith('-L')]
    output('cc', program, *flags, *libraries, '-o', temp / 'linux')
    check('Linux', temp / 'linux')

    ndk = os.environ.get('ANDROID_NDK_HOME') or max((Path.home() / 'Android/Sdk/ndk').iterdir())
    clang = Path(ndk) / 'toolchains/llvm/prebuilt/linux-x86_64/bin/clang'
    for abi, target, runner in (('arm64-v8a', 'aarch64-linux-android24', ['qemu-aarch64']),
                                ('armeabi-v7a', 'armv7a-linux-androideabi24', ['qemu-arm']),
                                ('x86_64', 'x86_64-linux-android24', []), ('x86', 'i686-linux-android24', [])):
        built = temp / abi
        output(clang, f'--target={target}', '-Os', '-w', '-static', '-include', ROOT / 'android/sqlite_config.h',
               f'-I{source}', program, source / 'sqlite3.c', '-lm', '-o', built)
        # Android's 32-bit C library ends a process whose number is above 65535.
        if abi in ('armeabi-v7a', 'x86') and int(Path('/proc/sys/kernel/pid_max').read_text()) > 65535:
            code = built.read_bytes()
            assert all(name in code for name in (b'json_each', b'json_group_array', b'sqrt')), abi
            print(f'PASS SQLite for Android {abi} has the functions; not run, process numbers are too high here')
            continue
        check(f'Android {abi}', *runner, built)

    windows = ROOT / 'build/windows'
    output('x86_64-w64-mingw32-gcc', program, f'-I{windows}/include', windows / 'lib/libsqlite3.a',
           '-o', temp / 'windows.exe')
    shutil.copy(ROOT / 'build/sqlite3.dll', temp)
    hidden = {key: value for key, value in os.environ.items() if key not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    check('Windows', 'wine', temp / 'windows.exe', env={**hidden, 'WINEDEBUG': '-all', 'WINEPREFIX': str(temp / 'wine')})
