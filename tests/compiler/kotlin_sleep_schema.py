"""Compare Ziran's Kotlin Room metadata with Sleep's exports and generated Android SQL.

Run python3 tests/compiler/kotlin_sleep_schema.py ../../kryon/sleep after compileDebugKotlin.
"""
import argparse
from contextlib import closing
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest

from kotlin_sleep import ROOT

sys.path.insert(0, str(ROOT / 'tools'))
sys.path.insert(0, str(ROOT / 'tests/coverage/android/sleep-host'))
import room_schema
from room import contents, create, generated_sql, seed


def round_trip(directory):
    with tempfile.TemporaryDirectory() as tmp:
        source = Path(tmp) / 'Schema.kt'
        image = source.with_suffix('.zx')
        source.write_text(room_schema.generate(directory) + 'fun main() { println(zxRoomSchema_SleepDb) }\n')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', source, '-o', image],
                       cwd=ROOT, env=env, check=True, timeout=30)
        return json.loads(subprocess.check_output([ROOT / 'build/ziran-run', image],
                                                  cwd=ROOT, env=env, timeout=10))


def main(app):
    check = unittest.TestCase()
    directory = app / 'schemas/xyz.waozi.sleep.SleepDb'
    generated = app / 'build/generated/ksp/debug/kotlin/xyz/waozi/sleep'
    data = round_trip(directory)
    check.assertEqual(data, room_schema.metadata(directory))
    schemas = [json.loads((directory / f'{v}.json').read_text())['database'] for v in range(1, 11)]
    check.assertEqual([v['identity'] for v in data['versions']], [s['identityHash'] for s in schemas])
    latest = schemas[-1]
    check.assertIn(latest['identityHash'], (generated / 'SleepDb_Impl.kt').read_text())
    check.assertEqual(data['setup'], latest['setupQueries'])
    check.assertEqual(data['create'], [e['createSql'].replace('${TABLE_NAME}', e['tableName'])
                                       for e in latest['entities']])
    for index, step in enumerate(data['versions']):
        check.assertEqual(step['upgrade'], generated_sql(generated, index) if index else [])
    for original in schemas:
        with closing(sqlite3.connect(':memory:')) as db, closing(sqlite3.connect(':memory:')) as ref:
            create(db, original)
            seed(db, original)
            create(ref, latest)
            for table, (columns, rows) in contents(db).items():
                if table != 'room_master_table':
                    names = ','.join(f'`{c[1]}`' for c in columns)
                    params = ','.join('?' for _ in columns)
                    ref.executemany(f'INSERT INTO `{table}` ({names}) VALUES ({params})', rows)
            for step in data['versions'][original['version']:]:
                for sql in step['upgrade']:
                    db.execute(sql)
            for sql in data['setup']:
                db.execute(sql)
            check.assertEqual(contents(db), contents(ref), f"Upgrade from {original['version']}")
    entity = latest['entities'][0]
    fields = entity['fields']
    for change in [[], [dict(entity, fields=fields[:-1])],
                   [dict(entity, fields=[dict(fields[0], columnName='renamed'), *fields[1:]])],
                   [dict(entity, fields=fields + [dict(columnName='added', affinity='TEXT', notNull=True)])]]:
        with check.assertRaises(ValueError):
            room_schema.migration(dict(entities=[entity]), dict(version=11, entities=change))
    with check.assertRaises(ValueError):
        room_schema.table_sql(dict(entity, tableName='bad`name'))
    print('Sleep Room metadata passed Kotlin/ZX, 9 KSP migrations, 10 SQLite schemas and 5 invalid changes')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    main(parser.parse_args().sleep.resolve())
