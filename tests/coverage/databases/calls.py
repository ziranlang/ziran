"""Record direct C API calls made by successful ZX clients, independently of linking.

Each client runs from a saved ZX image. Where NATIVE names a pinned library, the same
source also runs as a native C program, and both must print the same text.
"""
import argparse
from concurrent.futures import ThreadPoolExecutor
from datetime import UTC, datetime
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess
from tempfile import TemporaryDirectory

from client import DATA, ENV, ROOT
from inventory import FIXTURES, HEADERS, call_inputs

# Library names and definitions for native builds, such as the parts of a header that need a request.
NATIVE = {
    'sqlite-c': ('sqlite3', ['NATIVE_REFERENCE', 'TEST_SQLITE_REFERENCE', 'SQLITE_ENABLE_SESSION',
                             'SQLITE_ENABLE_PREUPDATE_HOOK', 'SQLITE_ENABLE_SNAPSHOT', 'SQLITE_ENABLE_NORMALIZE']),
    'duckdb': ('duckdb', ['REFERENCE']),
}
# Clients of the portable reader, which the original library does not have.
ZX_ONLY = {('duckdb', 'result_errors')}
TRACE = b'\nZX-CALLS '


def client_environment():
    # Keep the profile local to the clients, even when the SDK runner has
    # already been linked against a different SQLite installation.
    home = ROOT / 'modules/sqlite/build/linux'
    lib = home / 'lib'
    if not (lib / 'libsqlite3.so.0').is_file():
        raise SystemExit('Build SQLite with python3 -B modules/sqlite/build-linux.py')
    packages = ROOT / 'modules/duckdb/build/linux/lib/pkgconfig'
    if not (packages / 'duckdb.pc').is_file():
        raise SystemExit('Get DuckDB with python3 -B modules/duckdb/build-linux.py')

    def first(path, name):
        return os.pathsep.join([str(path), *filter(None, [ENV.get(name)])])
    return dict(ENV, SQLITE_HOME=str(home), LD_LIBRARY_PATH=first(lib, 'LD_LIBRARY_PATH'),
                PKG_CONFIG_PATH=first(packages, 'PKG_CONFIG_PATH'))


def output(source, command, directory, env):
    """Run one client with its own empty directory for database files."""
    directory.mkdir()
    env = dict(env, SQLITE_TEST_DIR=str(directory), DUCKDB_TEST_DIR=str(directory))
    proc = subprocess.run(command, cwd=ROOT, env=env, capture_output=True, timeout=90)
    if proc.returncode:
        raise RuntimeError(f'{source.name} failed: {proc.stderr[-1000:]!r} {proc.stdout[-200:]!r}')
    return proc.stdout


def native(key, source):
    return key in NATIVE and (key, source.stem) not in ZX_ONLY


def run(work, key, names, source, env):
    if not names or any(not re.fullmatch(r'[A-Za-z_]\w*', name) for name in names):
        raise ValueError('Invalid API names')
    work.mkdir()
    # Record calls after public headers so implementation helpers earn no hits.
    wrapper = work / 'instrument.c'
    defines = '\n'.join(f'#define {name}(...) (zx_coverage_hit({i}), {name}(__VA_ARGS__))'
                        for i, name in enumerate(names))
    wrapper.write_text(f'''#include <{HEADERS[key]}>
#include <stdio.h>
static unsigned char zx_hits[{len(names)}];
static void zx_coverage_hit(int i) {{ zx_hits[i] = 1; }}
{defines}
#define main zx_fixture
#include "{os.path.relpath(source, work)}"
#undef main
int main(void) {{
  int rc = zx_fixture();
  printf("\\nZX-CALLS %d ", rc);
  for (int i = 0; i < {len(names)}; ++i) putchar(zx_hits[i] ? '1' : '0');
  putchar('\\n');
  return rc;
}}
''')
    image = work / 'instrument.zx'
    subprocess.run([ROOT / 'build/ziran-compile', 'build', wrapper, '--target', 'zx', '-o', image],
                   cwd=ROOT, env=env, check=True, stdout=subprocess.DEVNULL, timeout=90)
    text = output(source, [ROOT / 'ziran', 'run', image], work / 'zx', env)
    if native(key, source):
        library, defines = NATIVE[key]
        home = ROOT / 'modules' / FIXTURES[key][0] / 'build/linux'
        binary = work / 'native'
        subprocess.run(['cc', '-std=c99', '-D_GNU_SOURCE', '-w', *('-D' + d for d in defines), wrapper, '-I', home / 'include', '-L', home / 'lib', f'-Wl,-rpath,{home / "lib"}',
                        '-l' + library, '-lm', '-o', binary], check=True, timeout=90)
        reference = output(source, [binary], work / 'reference', env)
        # A test can call more on the native side, for example to check the library version.
        if reference.partition(TRACE)[0] != text.partition(TRACE)[0]:
            raise RuntimeError(f'{source.name} printed different text on ZX and natively')
    match = re.search(rb'\nZX-CALLS 0 ([01]+)\n\Z', text)
    if not match or len(match[1]) != len(names) or b'1' not in match[1]:
        raise RuntimeError(f'{source.name} produced no valid call trace')
    return [name for name, flag in zip(names, match[1]) if flag == ord('1')]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    inputs = call_inputs(ROOT)
    env = client_environment()
    subprocess.run([ROOT / 'ziran', 'run', DATA / 'example.c'], cwd=ROOT, env=env, check=True, timeout=90)
    clients = json.loads((DATA / 'client.json').read_bytes())
    output = DATA / 'calls.json'
    records = {}
    with TemporaryDirectory(prefix='zx-client-calls-') as directory:
        work = Path(directory).resolve()
        engine = work / 'engine.c'
        engine.write_text('#include <sqlite3.h>\nint main(void) { return sqlite3_libversion_number() != 3050004 '
                          '|| !sqlite3_compileoption_used("ENABLE_COLUMN_METADATA") '
                          '|| !sqlite3_compileoption_used("ENABLE_STMT_SCANSTATUS") '
                          '|| !sqlite3_compileoption_used("ENABLE_UPDATE_DELETE_LIMIT"); }\n')
        subprocess.run([ROOT / 'ziran', 'run', engine], cwd=ROOT, env=env, check=True, timeout=90)
        control = work / 'control.c'
        control.write_text('int main(void) { char out[8]; if (0) mysql_hex_string(out,"a",1); '
                           'return mysql_escape_string(out,"a",1) != 1; }\n')
        if run(work / 'control', 'mysql', ['mysql_hex_string', 'mysql_escape_string'], control, env) != [
                'mysql_escape_string']:
            raise RuntimeError('The inactive branch was counted or the executed call was lost')
        linked = {key: [name for name, row in client['functions'].items() if row['status'] == 'pass']
                  for key, client in clients.items()}
        with ThreadPoolExecutor(4) as pool:
            jobs = {(key, filename): pool.submit(run, work / f'{key}-{filename}', key, linked[key],
                                                 ROOT / 'modules' / module / 'tests' / (filename + '.c'), env)
                    for key, (module, files) in FIXTURES.items() for filename in files}
        for key, (module, files) in FIXTURES.items():
            tests = {}
            for filename in files:
                source = ROOT / 'modules' / module / 'tests' / (filename + '.c')
                hits = jobs[key, filename].result()
                tests[source.relative_to(ROOT).as_posix()] = {
                    'sha256': sha256(source.read_bytes()).hexdigest(), 'native': native(key, source), 'calls': hits}
                print(source.name, len(hits), 'calls')
            records[key] = tests
            print(key, len({f for fixture in tests.values() for f in fixture['calls']}), '/',
                  len(clients[key]['functions']))
    if inputs != call_inputs(ROOT):
        raise SystemExit('Database client inputs changed during execution')
    if args.check:
        saved = json.loads(output.read_bytes())
        if saved['clients'] != records or saved.get('inputs') != inputs:
            raise SystemExit('Client execution coverage changed. Rerun calls.py.')
    else:
        snapshot = dict(utc=datetime.now(UTC).date().isoformat(), inputs=inputs, clients=records)
        output.write_text(json.dumps(snapshot, indent=2) + '\n')


if __name__ == '__main__':
    main()
