"""Extract complete client entry lists from pinned upstream release files."""
from datetime import UTC, datetime
from hashlib import sha256
import json
import os
from pathlib import Path
import re
from urllib.request import urlopen

SOURCES = {
    'sqlite-c': ('SQLite C API', 'SQLite 3.50.4', 'sqlite/sqlite/version-3.50.4/src/sqlite.h.in',
                 'abd1514e0351f79393d1be882830afdb40a8099e8257f311f0bfdf8486f11bea'),
    'postgresql': ('PostgreSQL', 'libpq 17.4', 'postgres/postgres/REL_17_4/src/interfaces/libpq/exports.txt',
                   '859f8735a7105202f9aec9c5c394d00ad144f9236245fcf5ff294171626f61ca'),
    'mysql': ('MySQL', 'libmysqlclient 8.4.4', 'mysql/mysql-server/mysql-8.4.4/libmysql/CMakeLists.txt',
              '887bbee56fcbd15b8c825582df079393107aeaeab1ac38b0c7d913e3a709ae33'),
    'mariadb': ('MariaDB', 'MariaDB client API, December 2026',
                'mariadb-corporation/mariadb-docs/a6d603eebfd4bc1ef4657732ae3d945bce5a9ba1/connectors/SUMMARY.md',
                'bc83c4c08401dea3ba4a6c7c1fc739092225482c01e4c40482c3c6973c9991d5'),
    'duckdb': ('DuckDB', 'DuckDB 1.2.2', 'duckdb/duckdb/v1.2.2/src/include/duckdb.h',
               '0ee9d5f57be00e0965fa5f0d35a4bb32b8c634a286f3709c33a8cf76100582c2'),
}
# A second page with names of functions.
MORE_SOURCES = {
    'mariadb': ('mariadb-corporation/mariadb-docs/a6d603eebfd4bc1ef4657732ae3d945bce5a9ba1/server/reference/'
                'product-development/mariadb-internals/using-mariadb-with-your-programs-api/'
                'non-blocking-client-library/non-blocking-api-reference.md',
                '6862b509458a2373a1e4156b415c45e349554ebea7c46298290a56ad873c0c33'),
}


HEADERS = {'sqlite-c': 'sqlite3.h', 'postgresql': 'libpq-fe.h',
           'mysql': 'mysql.h', 'mariadb': 'mysql.h', 'duckdb': 'duckdb.h'}
# Further headers that declare functions of a library.
MORE_HEADERS = {'mysql': ('mysql/client_plugin.h',)}
FIXTURES = {
    'sqlite-c': ('sqlite', ['portable', 'str', 'statement', 'functions', 'hooks', 'engine', 'vfs', 'vtab', 'session',
                            'extension']),
    'postgresql': ('libpq', ['client', 'results', 'conninfo', 'encoding', 'print', 'connection', 'queries', 'streams',
                             'objects']),
    'mysql': ('mysql', ['client', 'options', 'trace', 'statements', 'results', 'connection', 'queries',
                        'prepared', 'plugins', 'files', 'service']),
    'mariadb': ('mysql', ['mariadb', 'signin']),
    'duckdb': ('duckdb', ['values', 'result_errors', 'database', 'append', 'callbacks', 'tables', 'arrow']),
}
# Sources of the Linux providers. Their quoted includes follow.
PROVIDERS = {
    'sqlite': ('database.c', 'posix.c', 'file.c', 'build-linux.py', 'tests/extension.py',
               'tests/extension_library.c', 'tests/extension_named.c'),
    'duckdb': ('engine.c', 'build-linux.py'),
    'libpq': ('engine.c', 'build-linux.py', 'tests/server.py'),
    'mysql': ('host.c', 'tests/download.py', 'tests/server.py', 'tests/mariadb.py', 'tests/service.py'),
}

WINDOWS = 'Windows only. The pinned Linux library does not contain it.'
DEBUG = 'Only in SQLite builds with SQLITE_DEBUG. The pinned release library does not contain it.'
NO_OP = 'Deprecated. SQLite keeps the name but the function does nothing.'
PRIVATE = "An internal function of Oracle's library without documentation. Ziran's own client does not have it."
NATIVE_PLUGIN = ("Loads native code from a file, which Ziran's own client does not do. "
                 'mysql_client_register_plugin adds a plugin that the program contains.')
# Functions that have nothing to run here. They stay listed, with the reason, and earn no credit.
NOT_APPLICABLE = {
    'sqlite-c': {
        'sqlite3_win32_set_directory': WINDOWS,
        'sqlite3_win32_set_directory8': WINDOWS,
        'sqlite3_win32_set_directory16': WINDOWS,
        'sqlite3_activate_cerod': 'Part of a proprietary SQLite extension. The public library does not contain it.',
        'sqlite3_mutex_held': DEBUG,
        'sqlite3_mutex_notheld': DEBUG,
        'sqlite3_global_recover': NO_OP,
        'sqlite3_thread_cleanup': NO_OP,
        'sqlite3_memory_alarm': NO_OP,
    },
    'postgresql': {'pgresStatus': 'A table of texts, not a function. PQresStatus reads it.'},
    'mysql': {
        'mysql_debug': 'Writes a trace only in debug builds of the library. The pinned release library does nothing.',
        'handle_options': PRIVATE,
        'my_load_defaults': PRIVATE,
        'my_make_scrambled_password': PRIVATE,
        'mysql_load_plugin': NATIVE_PLUGIN,
        'mysql_load_plugin_v': NATIVE_PLUGIN,
        'mysql_stmt_param_metadata': 'Never written upstream. The library always returns NULL.',
    },
}


def headers(key):
    """All headers of a client, its main header first."""
    return HEADERS[key], *MORE_HEADERS.get(key, ())


def call_inputs(root):
    """Hash client wrappers, local headers and Linux database provider sources."""
    modules = root / 'modules'
    include = root / 'src/compiler/frontends/c99/include'
    directory = root / 'tests/coverage/databases'
    files = [directory / name for name in ('calls.py', 'inventory.py', 'example.c')]
    files.extend(include / header for key in HEADERS for header in headers(key))
    files.extend(modules / module / name for module, names in PROVIDERS.items() for name in names)
    for module, fixtures in FIXTURES.values():
        files.extend(modules / module / 'tests' / (name + '.c') for name in fixtures)
    inputs = {}
    while files:
        path = files.pop()
        key = path.relative_to(root).as_posix()
        if key in inputs:
            continue
        source = path.read_bytes()
        inputs[key] = sha256(source).hexdigest()
        # Quoted includes can form cycles, e.g. libpq-fe.h and libpq-events.h.
        for name in re.findall(rb'^\s*#\s*include\s*"([^"]+)"', source, re.M):
            target = (path.parent / name.decode()).resolve()
            if target.is_relative_to(modules) and target.is_file():
                files.append(target)
    return dict(sorted(inputs.items()))


def functions(db, text):
    if db == 'sqlite-c':
        for declaration in re.findall(r'^SQLITE_API\s+([^;]+);', text, re.M):
            if 'SQLITE_EXTERN' in declaration:
                continue
            name = re.search(r'\b(sqlite3\w+)\s*\(', declaration)
            if not name:
                raise ValueError(declaration)
            yield name[1], 'SQLite' if name[1].startswith('sqlite3_') else 'Extensions'
    if db == 'postgresql':
        for line in text.splitlines():
            fields = line.partition('#')[0].split()
            if fields:
                name, ordinal = fields
                if not ordinal.isdecimal():
                    raise ValueError(line)
                yield name, 'Large objects' if name.startswith('lo_') else 'libpq'
    if db == 'mysql':
        text = re.sub(r'#.*', '', text)
        for group, label in [('FUNCTIONS', 'Client API'), ('FUNCTIONS_UNDOCUMENTED', 'Undocumented exports'),
                             ('NONBLOCKING_FUNCTIONS', 'Nonblocking API')]:
            body = text.split('SET(CLIENT_API_' + group + '\n', 1)[1].split(')', 1)[0].split('CACHE', 1)[0]
            for name in body.split():
                if not re.fullmatch(r'\w+', name):
                    raise ValueError(name)
                yield name, label
    if db == 'mariadb':
        text = text.replace('\\', '')
        names = {}
        sections = {'mariadb-binlogreplication-api-reference': 'Binary log',
                    'api-prepared-statement-functions': 'Prepared statements', 'api-functions': 'Client API'}
        for name, section in re.findall(r'\* \[(\w+)(?:\(\))?\]\(mariadb-connector-c/([\w-]+)/', text):
            if name.startswith(('mysql_', 'mariadb_')) and section in sections:
                names[name] = sections[section]
        for name in re.findall(r'\b(mysql_\w+)\s*\(', text.partition('# Non-Blocking API Reference')[2]):
            names.setdefault(name, 'Nonblocking API')
        yield from names.items()
    if db == 'duckdb':
        for declaration in re.findall(r'^DUCKDB_C_API\s+([^;]+);', text, re.M):
            name = re.search(r'\b(duckdb_\w+)\s*\(', declaration)
            if not name:
                raise ValueError(declaration)
            yield name[1], 'C API'


def refresh():
    inventories = {}
    for key, (title, release, path, digest) in SOURCES.items():
        text = ''
        for path, wanted in ((path, digest), *([MORE_SOURCES[key]] if key in MORE_SOURCES else [])):
            if key == 'sqlite-c':
                prefix = Path(os.environ.get('SQLITE_HOME', Path.home() / '.local/sqlite3'))
                data = (prefix / 'include/sqlite3.h').read_bytes()
            else:
                with urlopen('https://raw.githubusercontent.com/' + path, timeout=30) as response:
                    data = response.read()
            if sha256(data).hexdigest() != wanted:
                raise ValueError(f'Upstream source changed for {title}')
            text += data.decode()
        rows = sorted(functions(key, text))
        if key == 'mariadb':
            # The functions that MySQL has as well count in its inventory only.
            shared = {name for name, _ in inventories['mysql']['functions']}
            rows = [row for row in rows if row[0] not in shared]
        if not rows or len({row[0] for row in rows}) != len(rows):
            raise ValueError(f'Empty or duplicate {title} function inventory')
        inventories[key] = dict(sha256=digest, utc=datetime.now(UTC).date().isoformat(), functions=rows)
        print(title, release, len(rows))
    Path(__file__).with_name('inventory.json').write_text(json.dumps(inventories, indent=2) + '\n')


if __name__ == '__main__':
    refresh()
