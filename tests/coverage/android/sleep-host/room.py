"""Check Sleep's actual Room migrations and DAO SQL through Ziran's SQLite adapter."""
import argparse
from contextlib import closing
import json
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
NOTE = "L'été 🌙\n第二夜"
START = 1767200000123


def generated_sql(folder, version):
    path = folder / f'SleepDb_AutoMigration_{version}_{version + 1}_Impl.kt'
    source = path.read_text()
    if f'super({version}, {version + 1})' not in source:
        raise ValueError(f'Wrong migration version in {path}')
    body = source.split('fun migrate(connection: SQLiteConnection) {', 1)[1].split('\n  }', 1)[0]
    statements = []
    for line in body.strip().splitlines():
        match = re.fullmatch(r'connection\.execSQL\((".*")\)', line.strip())
        if not match:
            raise ValueError(f'Unsupported migration in {path}: {line}')
        statements.append(json.loads(match[1]))
    if not statements:
        raise ValueError(f'No SQL in {path}')
    return statements


def create(db, schema):
    for entity in schema['entities']:
        if entity.get('indices') or entity.get('foreignKeys') or schema.get('views'):
            raise ValueError('Update the schema checks for new constraints or views')
        db.execute(entity['createSql'].replace('${TABLE_NAME}', entity['tableName']))
    for sql in schema['setupQueries']:
        db.execute(sql)
    db.execute(f"PRAGMA user_version={schema['version']}")


def seed(db, schema):
    for entity in schema['entities']:
        name = entity['tableName']
        fields = entity['fields']
        values = [f"{name} {field['columnName']} 🌙" if field['affinity'] == 'TEXT'
                  else START + i for i, field in enumerate(fields)]
        db.execute(f'INSERT INTO `{name}` VALUES ({",".join("?" for _ in fields)})', values)


def contents(db):
    tables = [row[0] for row in db.execute("SELECT name FROM sqlite_master WHERE type='table'")]
    return {table: (list(db.execute(f'PRAGMA table_info(`{table}`)')),
                    list(db.execute(f'SELECT * FROM `{table}`'))) for table in tables}


def check(folder, binary, original, latest, sql, update, query):
    path = folder / 'sleep.db'
    with closing(sqlite3.connect(path)) as db:
        create(db, original)
        seed(db, original)
        db.commit()
        before = contents(db)
    # Independent reference from the exported final schema, without using any migration.
    with closing(sqlite3.connect(':memory:')) as ref:
        create(ref, latest)
        for entity in original['entities']:
            name = entity['tableName']
            columns = ','.join('`' + f['columnName'] + '`' for f in entity['fields'])
            values = before[name][1][0]
            ref.execute(f'INSERT INTO `{name}` ({columns}) VALUES ({",".join("?" for _ in values)})', values)
        ref.execute('UPDATE Night SET note=? WHERE start=?', (NOTE, START))
        after = contents(ref)
    for end, schema, expected in [('ROLLBACK', original, before), ('COMMIT', latest, after)]:
        subprocess.run([binary, folder, sql, NOTE, update, query, end], check=True, timeout=10)
        with closing(sqlite3.connect(path)) as db:
            if db.execute('PRAGMA integrity_check').fetchall() != [('ok',)]:
                raise ValueError('SQLite integrity check failed')
            if db.execute('PRAGMA user_version').fetchone()[0] != schema['version'] or contents(db) != expected:
                raise ValueError(f"Unexpected database after {end} from version {original['version']}")
    path.unlink()


def main(app):
    folder = app / 'build/generated/ksp/debug/kotlin/xyz/waozi/sleep'
    schemas = {int(path.stem): json.loads(path.read_text())['database']
               for path in (app / 'schemas/xyz.waozi.sleep.SleepDb').glob('*.json')}
    if sorted(schemas) != list(range(1, 11)) or any(k != v['version'] for k, v in schemas.items()):
        raise ValueError('Expected Sleep Room schemas 1–10')
    latest = schemas[max(schemas)]
    if latest['identityHash'] not in (folder / 'SleepDb_Impl.kt').read_text():
        raise ValueError('Rebuild Sleep with compileDebugKotlin')
    migrations = {v: generated_sql(folder, v) for v in range(1, max(schemas))}
    dao = (folder / 'Store_Impl.kt').read_text()
    update = 'UPDATE Night SET note=? WHERE start=?'
    query = 'SELECT * FROM Night ORDER BY start DESC'
    if any(f'val _sql: String = "{statement}"' not in dao for statement in (update, query)):
        raise ValueError('Review changed Store SQL')
    with tempfile.TemporaryDirectory(prefix='sleep-room-') as tmp:
        work = Path(tmp)
        binary = work / 'room'
        sqlite = Path(os.environ.get('SQLITE_HOME', Path.home() / '.local/sqlite3'))
        subprocess.run(['cc', '-std=c11', '-D_GNU_SOURCE', '-Wall', '-Wextra', '-Werror', '-Isrc',
                        f'-I{sqlite}/include', HERE / 'room.c', 'modules/sqlite/database.c',
                        'modules/sqlite/posix.c', 'modules/sqlite/file.c', 'src/zx/context.c',
                        'build/libzx.a', f'-L{sqlite}/lib', f'-Wl,-rpath,{sqlite}/lib',
                        '-lsqlite3', '-lm', '-ldl', '-lpthread', '-o', binary], cwd=ROOT, check=True)
        for version in sorted(schemas):
            sql = [s for step in range(version, max(schemas)) for s in migrations[step]]
            sql.extend(latest['setupQueries'])
            sql.append(f"PRAGMA user_version={latest['version']}")
            check(work, binary, schemas[version], latest, ';\n'.join(sql), update, query)
        print('Sleep Room schemas 1–10: rollback, commit, reopen, bound note and full row comparison passed')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    main(parser.parse_args().sleep.resolve())
