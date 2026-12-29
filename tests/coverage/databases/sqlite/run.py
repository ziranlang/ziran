"""Regenerate results.json with the SDK Linux runtime archive and SQLite 3.50.4."""
import argparse
import datetime
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
MODULE = ROOT / 'modules/sqlite'
SQLITE = Path(os.environ.get('SQLITE_HOME', Path.home() / '.local/sqlite3'))
BASE = 'https://sqlite.org/'
VERSION = '3.50.4'
features = {}
results = []


# These debug switches write diagnostics to stdout and have no SQL result.
TRACE = {'parser_trace': 'parser:', 'vdbe_addoptrace': 'Init', 'vdbe_debug': 'VDBE Trace',
         'vdbe_listing': 'VDBE Program Listing', 'vdbe_trace': 'VDBE Trace'}


def feature(group, name, page, case=None, method='sql'):
    slug = re.sub('[^a-z0-9]+', '-', (group + '-' + name).lower()).strip('-')
    assert slug not in features, slug
    url = page if page.startswith('https:') else BASE + page + '.html'
    item = dict(id=slug, name=name, category=group, url=url, status='untested', cases=[])
    features[slug] = item
    if case is None:
        return
    setup, query, column, expected = case
    detail = ('; '.join(filter(None, [setup, query])) + f' → {column} = {expected}'
              if method in ('sql', 'extension') else query)
    with tempfile.TemporaryDirectory(dir=work) as root:
        proc = subprocess.run([binary, root, method, setup, query, column, expected],
                              env={**os.environ, 'XDG_DATA_HOME': root},
                              cwd=root, capture_output=True, text=True, timeout=10)
    item['status'] = 'fail' if proc.returncode else 'pass'
    if group == 'Pragmas' and name in TRACE:
        detail += f' and stdout contains {TRACE[name]!r}'
        if TRACE[name] not in proc.stdout:
            item['status'] = 'fail'
            detail += ' | missing debug output'
    if proc.returncode:
        detail += ' | ' + (proc.stderr.strip() or f'exit {proc.returncode}')[:300]
    if item['status'] == 'fail':
        print(slug, detail)
    case_id = 'linux-' + slug
    item['cases'].append(case_id)
    results.append(dict(id=case_id, status=item['status'], detail=detail))


def predicate(expr, setup=''):
    return setup, 'SELECT (' + expr + ') AS ok', 'ok', '1'


def api():
    declarations = (MODULE / 'sqlite.ts').read_text()
    methods = re.findall(r'^  (\w+): \(', declarations.split('interface Database {')[1].split('}')[0], re.M)
    exports = re.findall(r'export const (\w+):', declarations)
    checks = dict(open='Reopen a named database and read persisted data',
                  openAt='Create, reopen existing file and update it',
                  openReadOnly='Read saved rows and reject UPDATE',
                  ready='Ready before close and false afterwards',
                  close='Reject SELECT after close', error='Missing file reports an open error',
                  autocommit='True → false → true across BEGIN and ROLLBACK',
                  int64='Bind maximum signed 64-bit value without precision loss',
                  query='Round-trip quoted text through a bound parameter and named column',
                  run='Bind an update and verify two changes and their sum',
                  exec='Create and populate a table in one call, then count rows')
    adapter = (MODULE / 'database.c').read_text()
    assert set(exports) | {'statement', 'engine'} == set(re.findall(r'zx_register_native\(r, "sqlite\.(\w+)"', adapter))
    assert set(methods) == set(re.findall(r'bind\(r, methods, "(\w+)"', adapter))
    assert set(checks) <= set(exports + methods)
    feature('C statement provider', 'sqlite.statement',
            'https://git.waozi.xyz/ziran/sqlite/src/branch/master/statement_provider.h',
            ('', 'Open memory database, prepare SELECT ?1 * 2, bind 21.25, read 42.5, finalize and close', '', ''),
            'statement')
    feature('C engine provider', 'sqlite.engine',
            'https://git.waozi.xyz/ziran/sqlite/src/branch/master/engine_ops.h',
            ('', 'Open a memory database, refuse a relative path and a missing folder, close', '', ''), 'engine')
    for name in exports + methods:
        label = ('Database.' if name in methods else '') + name + '()'
        feature('Ziran API', label, 'https://git.waozi.xyz/ziran/sqlite/src/branch/master/sqlite.ts',
                ('', checks[name], '', '') if name in checks else None, name)


def inventory(extended):
    api()
    lines = (HERE / 'cases.txt').read_text().splitlines()
    if extended:
        lines.extend((HERE / 'extensions.txt').read_text().splitlines())
    for line in lines:
        if not line or line.startswith('#'):
            continue
        if line.startswith('['):
            group, page = line[1:-1].split(':')
            continue
        name, _, test = line.partition(' | ')
        setup, _, expr = test.rpartition(' | ')
        case = predicate(expr, setup) if test else None
        if expr.startswith('@'):
            column, expected, query = expr[1:].split(' ', 2)
            case = setup, query, column, expected
        if ':' in name:
            name, link = name.split(':')
        else:
            link = page
        feature(group, name, link, case, 'extension' if name == 'load_extension' else 'sql')
    assert len(features) == len(results), 'Missing behavioral probe'
    audit_catalog()


def audit_catalog():
    # Registrations can expose inventory omissions but never earn a pass.
    functions = {'Core functions', 'Math functions', 'Aggregate functions',
                 'Date and time', 'Window functions', 'JSON', 'Expressions', 'Full-text search',
                 'Spatial indexes', 'Polygon functions'}
    for table, groups in [('pragma_function_list', functions), ('pragma_pragma_list', {'Pragmas'})]:
        names = {f['name'].lower() for f in features.values() if f['category'] in groups}
        if table == 'pragma_function_list':
            # JSON operators have descriptive labels. These two helpers are internal.
            names.update({'->', '->>', 'subtype', 'sqlite_log'})
            # Native tokenizer/API pointer exchange and internal debug controls
            # are outside the SQL interface exposed to ZX programs.
            names.update({'fts3_tokenizer', 'fts5', 'geopoly_debug'})
        known = ','.join("'" + n.replace("'", "''") + "'" for n in sorted(names))
        query = (f"SELECT coalesce(group_concat(DISTINCT name),'none') AS missing "
                 f"FROM {table} WHERE lower(name) NOT IN ({known})")
        with tempfile.TemporaryDirectory(dir=work) as root:
            subprocess.run([binary, root, 'sql', '', query, 'missing', 'none'],
                           check=True, timeout=10)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--extensions', action='store_true', help='Test the module-built Linux engine')
    extended = parser.parse_args().extensions
    output = HERE / ('extensions.json' if extended else 'results.json')
    if extended:
        SQLITE = MODULE / 'build/linux'
        for name in ['include/sqlite3.h', 'lib/libsqlite3.so', 'lib/libsqlite3.so.0']:
            if not (SQLITE / name).is_file():
                raise SystemExit('Build the Linux engine with python3 modules/sqlite/build-linux.py')
    with tempfile.TemporaryDirectory(prefix='sqlite-coverage-') as work:
        binary = Path(work) / 'probe'
        subprocess.run(['cc', '-std=c11', '-D_GNU_SOURCE', '-Wall', '-Wextra', '-Werror',
                        '-Isrc', '-Imodules', '-I' + str(SQLITE / 'include'), HERE / 'probe.c',
                        MODULE / 'posix.c', MODULE / 'file.c', 'src/zx/context.c', 'build/libzx.a',
                        '-L' + str(SQLITE / 'lib'), '-Wl,-rpath,' + str(SQLITE / 'lib'),
                        '-lsqlite3', '-lm', '-ldl', '-lpthread', '-o', binary], cwd=ROOT, check=True)
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(SQLITE / 'include'), HERE / 'extension.c',
                        '-o', Path(work) / 'coverage.so'], check=True)
        if extended:
            # A same-version library on LD_LIBRARY_PATH must not silently change this profile.
            linked = subprocess.check_output(['ldd', binary], text=True)
            line = next((x for x in linked.splitlines() if 'libsqlite3.so.0 =>' in x), '')
            if not line or not (SQLITE / 'lib/libsqlite3.so.0').samefile(line.split()[2]):
                raise RuntimeError('Expected the module-built SQLite engine')
        inventory(extended)
    paths = [HERE / name for name in ('probe.c', 'extension.c', 'run.py', 'cases.txt')]
    paths += [MODULE / name for name in ('sqlite.ts', 'database.c', 'database.h', 'file.c', 'posix.c', 'native.json')]
    paths += [MODULE / name for name in ('statement_ops.h', 'sql_text.h', 'engine_ops.h', 'engine_optional.h')]
    paths += sorted(MODULE.glob('*_provider.h'))
    paths += [ROOT / 'modules/text' / name for name in ('regex.h', 'unicode.h', 'ziran_text.h')]
    paths += [ROOT / 'src/zx/context.c', ROOT / 'src/zx/runtime.h']
    if extended:
        paths += [MODULE / 'build-linux.py', HERE / 'extensions.txt']
    report = dict(title='SQLite with extensions' if extended else 'SQLite', reference='SQLite ' + VERSION,
                  url=BASE + 'releaselog/3_50_4.html',
                  scope='Linux ZX native adapter • public callables, SQL statements and clauses, functions by name and family, pragmas and virtual tables',
                  utc=datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
                  features=list(features.values()), results=results,
                  inputs={str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in paths})
    output.write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n')
    print(len(features), 'features,', len(results), 'probes')
