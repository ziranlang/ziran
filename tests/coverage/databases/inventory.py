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
