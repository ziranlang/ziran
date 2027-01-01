"""Regenerate results.json with the SDK Linux runtime archive and SQLite 3.50.4.

Every check counts once, with the library that modules/sqlite/build-linux.py builds. The same
checks then run with a SQLite library without optional extensions, to list what needs them.
"""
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
ENGINE = MODULE / 'build/linux'
# The same release, built with the math functions as its only option.
PLAIN = Path(os.environ.get('SQLITE_HOME', Path.home() / '.local/sqlite3'))
BASE = 'https://sqlite.org/'
VERSION = '3.50.4'
features = {}
cases = {}

API = 'Ziran API'
EXTENSIONS = {'Virtual tables', 'Full-text search', 'Spatial indexes', 'Polygon functions'}
# Why a pragma cannot pass in a release build on Linux. The conditions are in tool/mkpragmatab.tcl of SQLite.
DEBUG = 'Only in SQLite builds for debugging. Release builds ignore this pragma.'
REASONS = {'parser_trace': DEBUG, 'stats': DEBUG, 'vdbe_addoptrace': DEBUG, 'vdbe_debug': DEBUG,
           'vdbe_listing': DEBUG, 'vdbe_trace': DEBUG,
           'data_store_directory': 'Only in SQLite for Windows.',
           'legacy_file_format': 'SQLite keeps the name, but the pragma no longer does anything.'}

# These debug switches write diagnostics to stdout and have no SQL result.
TRACE = {'parser_trace': 'parser:', 'vdbe_addoptrace': 'Init', 'vdbe_debug': 'VDBE Trace',
         'vdbe_listing': 'VDBE Program Listing', 'vdbe_trace': 'VDBE Trace'}


def feature(group, name, page, case, method='sql'):
    slug = re.sub('[^a-z0-9]+', '-', (group + '-' + name).lower()).strip('-')
    assert slug not in features, slug
    url = page if page.startswith('https:') else BASE + page + '.html'
    part = group if group == API else 'Extensions' if group in EXTENSIONS else 'SQL'
    features[slug] = dict(id=slug, name=name, category=group, part=part, url=url, cases=['linux-' + slug])
    cases[slug] = method, case


def observe(binary, slug):
    """Run one check in its own process and folder."""
    item = features[slug]
    method, (setup, query, column, expected) = cases[slug]
    detail = ('; '.join(filter(None, [setup, query])) + f' → {column} = {expected}'
              if method in ('sql', 'extension') else query)
    with tempfile.TemporaryDirectory(dir=work) as root:
        proc = subprocess.run([binary, root, method, setup, query, column, expected],
                              env={**os.environ, 'XDG_DATA_HOME': root},
                              cwd=root, capture_output=True, text=True, timeout=10)
    error = ''
    if proc.returncode:
        error = (proc.stderr.strip() or f'exit {proc.returncode}')[:300]
    if item['category'] == 'Pragmas' and item['name'] in TRACE:
        trace = TRACE[item['name']]
        detail += f' and stdout contains {trace!r}'
        if not error and trace not in proc.stdout:
            error = 'missing debug output'
    return detail, error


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
    assert set(checks) == set(exports + methods), 'Missing behavioral probe'
    feature(API, 'Statements for C programs',
            'https://git.waozi.xyz/ziran/sqlite/src/branch/master/statement_provider.h',
            ('', 'Open memory database, prepare SELECT ?1 * 2, bind 21.25, read 42.5, finalize and close', '', ''),
            'statement')
    feature(API, 'Connections for C programs',
            'https://git.waozi.xyz/ziran/sqlite/src/branch/master/engine_ops.h',
            ('', 'Open a memory database, refuse a relative path and a missing folder, close', '', ''), 'engine')
    for name in exports + methods:
        label = ('Database.' if name in methods else '') + name + '()'
        feature(API, label, 'https://git.waozi.xyz/ziran/sqlite/src/branch/master/sqlite.ts',
                ('', checks[name], '', ''), name)


def inventory():
    api()
    lines = [line for name in ('cases.txt', 'extensions.txt') for line in (HERE / name).read_text().splitlines()]
    for line in lines:
        if not line or line.startswith('#'):
            continue
        if line.startswith('['):
            group, page = line[1:-1].split(':')
            continue
        name, _, test = line.partition(' | ')
        setup, _, expr = test.rpartition(' | ')
        assert test, 'Missing behavioral probe: ' + name
        case = predicate(expr, setup)
        if expr.startswith('@'):
            column, expected, query = expr[1:].split(' ', 2)
            case = setup, query, column, expected
        if ':' in name:
            name, link = name.split(':')
        else:
            link = page
        feature(group, name, link, case, 'extension' if name == 'load_extension' else 'sql')


def audit_catalog(binary):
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


def build(name, home):
    """Link the module to the SQLite library in HOME."""
    binary = Path(work) / name
    # The runtime's class records leave trailing members out, which are then zero.
    subprocess.run(['cc', '-std=c11', '-D_GNU_SOURCE', '-Wall', '-Wextra', '-Wno-missing-field-initializers',
                    '-Werror', '-Isrc', '-Imodules', '-I' + str(home / 'include'), HERE / 'probe.c',
                    MODULE / 'posix.c', MODULE / 'file.c', 'src/zx/context.c', 'build/libzx.a',
                    '-L' + str(home / 'lib'), '-Wl,-rpath,' + str(home / 'lib'),
                    '-lsqlite3', '-lm', '-ldl', '-lpthread', '-o', binary], cwd=ROOT, check=True)
    # A same-version library on LD_LIBRARY_PATH must not silently change the measured one.
    linked = subprocess.check_output(['ldd', binary], text=True)
    line = next((x for x in linked.splitlines() if re.match(r'\s*libsqlite3\.so\S* => /', x)), '')
    if not line or not (home / 'lib/libsqlite3.so.0').samefile(line.split()[2]):
        raise RuntimeError(f'Expected the SQLite library in {home}')
    return binary


if __name__ == '__main__':
    argparse.ArgumentParser(description=__doc__).parse_args()
    for home, advice in [(ENGINE, 'Build it with python3 modules/sqlite/build-linux.py'),
                         (PLAIN, 'Set SQLITE_HOME to a SQLite 3.50.4 without optional extensions')]:
        if not (home / 'lib/libsqlite3.so.0').is_file():
            raise SystemExit(f'No SQLite library in {home}. {advice}')
    with tempfile.TemporaryDirectory(prefix='sqlite-coverage-') as work:
        subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-shared', '-fPIC',
                        '-I' + str(ENGINE / 'include'), HERE / 'extension.c',
                        '-o', Path(work) / 'coverage.so'], check=True)
        engine, plain = build('probe', ENGINE), build('plain', PLAIN)
        inventory()
        audit_catalog(engine)
        results, missing = [], {}
        for slug, item in features.items():
            detail, error = observe(engine, slug)
            item['status'] = 'fail' if error else 'pass'
            if error:
                print(slug, detail, '|', error)
                detail += ' | ' + error
                if item['category'] == 'Pragmas' and item['name'] in REASONS:
                    item['reason'] = REASONS[item['name']]
            results.append(dict(id='linux-' + slug, status=item['status'], detail=detail))
            _, without = observe(plain, slug)
            if error and not without:
                raise RuntimeError(f'{slug} passes only without extensions')
            if without and not error:
                missing[slug] = without
        if not {'virtual-tables-fts5', 'virtual-tables-r-tree'} <= missing.keys():
            raise RuntimeError(f'{PLAIN} has the optional extensions. Set SQLITE_HOME to a library without them')
    paths = [HERE / name for name in ('probe.c', 'extension.c', 'run.py', 'cases.txt', 'extensions.txt')]
    paths += [MODULE / name for name in ('sqlite.ts', 'database.c', 'database.h', 'file.c', 'posix.c', 'native.json')]
    paths += [MODULE / name for name in ('statement_ops.h', 'sql_text.h', 'engine_ops.h', 'engine_optional.h')]
    paths += [MODULE / 'build-linux.py', *sorted(MODULE.glob('*_provider.h'))]
    paths += [ROOT / 'modules/text' / name for name in ('regex.h', 'unicode.h', 'ziran_text.h')]
    paths += [ROOT / 'src/zx/context.c', ROOT / 'src/zx/runtime.h']
    report = dict(title='SQLite', reference='SQLite ' + VERSION, url=BASE + 'releaselog/3_50_4.html',
                  scope='Functions of the SQLite module, SQL statements and clauses, functions by name and family, '
                        'pragmas, full-text search, spatial indexes and other virtual tables. Tested on Linux.',
                  utc=datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ'),
                  features=list(features.values()), results=results, without_extensions=missing,
                  inputs={str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in paths})
    (HERE / 'results.json').write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n')
    print(len(features), 'checks,', sum(item['status'] == 'pass' for item in features.values()), 'passed,',
          len(missing), 'of them only with extensions')
