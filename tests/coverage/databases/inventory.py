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
    'duckdb': ('DuckDB', 'DuckDB 1.2.2', 'duckdb/duckdb/v1.2.2/src/include/duckdb.h',
               '0ee9d5f57be00e0965fa5f0d35a4bb32b8c634a286f3709c33a8cf76100582c2'),
}


HEADERS = {'sqlite-c': 'sqlite3.h', 'postgresql': 'libpq-fe.h',
           'mysql': 'mysql.h', 'duckdb': 'duckdb.h'}
# Further headers that declare functions of a library.
MORE_HEADERS = {'mysql': ('mysql/client_plugin.h', 'my_getopt.h', 'my_default.h')}
FIXTURES = {
    'sqlite-c': ('sqlite', ['portable', 'str', 'statement', 'functions', 'hooks', 'engine', 'vfs', 'vtab', 'session']),
    'postgresql': ('libpq', ['client', 'results', 'conninfo', 'encoding', 'print', 'connection', 'queries', 'streams',
                             'objects']),
    'mysql': ('mysql', ['client', 'options', 'trace', 'statements', 'results', 'connection', 'queries',
                        'prepared', 'plugins', 'files', 'arguments', 'service']),
    'duckdb': ('duckdb', ['values', 'result_errors', 'database', 'append', 'callbacks', 'tables', 'arrow']),
}
# Sources of the Linux providers. Their quoted includes follow.
PROVIDERS = {
    'sqlite': ('database.c', 'posix.c', 'file.c', 'build-linux.py'),
    'duckdb': ('engine.c', 'build-linux.py'),
    'libpq': ('engine.c', 'build-linux.py', 'tests/server.py'),
    'mysql': ('engine.c', 'build-linux.py', 'tests/server.py', 'tests/service.py'),
}

WINDOWS = 'Windows only. The pinned Linux library does not contain it.'
DEBUG = 'Only in SQLite builds with SQLITE_DEBUG. The pinned release library does not contain it.'
NO_OP = 'Deprecated. SQLite keeps the name but the function does nothing.'
EXTENSION = ('Loads native machine code into the host process. ZX programs may not do that, so the '
             'provider refuses it. Extensions written in C99 register with sqlite3_auto_extension.')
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
        'sqlite3_load_extension': EXTENSION,
        'sqlite3_enable_load_extension': EXTENSION,
    },
    'postgresql': {'pgresStatus': 'A table of texts, not a function. PQresStatus reads it.'},
    'mysql': {
        'mysql_debug': 'Writes a trace only in debug builds of the library. The pinned release library does nothing.',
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
    if db == 'duckdb':
        for declaration in re.findall(r'^DUCKDB_C_API\s+([^;]+);', text, re.M):
            name = re.search(r'\b(duckdb_\w+)\s*\(', declaration)
            if not name:
                raise ValueError(declaration)
            yield name[1], 'C API'


def refresh():
    inventories = {}
    for key, (title, release, path, digest) in SOURCES.items():
        if key == 'sqlite-c':
            prefix = Path(os.environ.get('SQLITE_HOME', Path.home() / '.local/sqlite3'))
            data = (prefix / 'include/sqlite3.h').read_bytes()
        else:
            with urlopen('https://raw.githubusercontent.com/' + path, timeout=30) as response:
                data = response.read()
        if sha256(data).hexdigest() != digest:
            raise ValueError(f'Upstream source changed for {title}')
        rows = sorted(functions(key, data.decode()))
        if not rows or len({row[0] for row in rows}) != len(rows):
            raise ValueError(f'Empty or duplicate {title} function inventory')
        inventories[key] = dict(sha256=digest, utc=datetime.now(UTC).date().isoformat(), functions=rows)
        print(title, release, len(rows))
    Path(__file__).with_name('inventory.json').write_text(json.dumps(inventories, indent=2) + '\n')


if __name__ == '__main__':
    refresh()
