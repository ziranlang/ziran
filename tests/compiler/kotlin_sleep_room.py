"""Exercise Sleep's Kotlin Room declarations with the native ZX SQLite provider.

Run python3 -B tests/compiler/kotlin_sleep_room.py ../../kryon/sleep from the SDK.
The directory fixture supplies the private path for this host-only test. It does
not exercise Android storage permissions, threading or lifecycle integration.
"""
import argparse
from contextlib import closing
import json
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import tempfile
import unittest

from kotlin_sleep_schema import ROOT, contents, create, room_schema, seed


HARNESS = '''
class DatabaseFile(val parent: String, val name: String)
class DatabaseDirectory(val root: String) {
    fun getDatabasePath(name: String) = DatabaseFile(root, name)
    fun open() = Room.databaseBuilder(this, SleepDb::class.java, "sleep.db").build()
}

suspend fun exercise(): Int {
    val database = DatabaseDirectory(DIRECTORY).open()
    try {
        val store: Store = database.store()
        if (store !== database.store()) return -1
        if (store.records().size > 0) return 0
        store.save(Night(100L, 200L))
        store.note(100L, "L'été 🌙")
        store.review(100L, 4, "tag")
        store.save(Dream(100L, "First"))
        store.save(Dream(100L, "Second"))
        store.save(Wake(7, 500))
        println(store.alarm(7)?.minute)
        println(store.latest()?.note)
        println(store.importNights(listOf(Night(300L, 400L), Night(150L, 190L), Night(600L, 700L))))
        println(store.retime(100L, 120L, 330L))
        println(store.retime(100L, 120L, 290L))
        return store.records().size
    } finally {
        database.close()
    }
}

fun main() {
    val work: suspend () -> Int = ::exercise
    work.startCoroutine(object : Continuation<Int> {
        override val context = EmptyCoroutineContext
        override fun resumeWith(result: Result<Int>) {
            if (result.exceptionOrNull() != null) println("rejected")
            else println(result.getOrThrow())
        }
    })
}
'''


def source(app, directory, schema):
    folder = app / 'src/main/java/xyz/waozi/sleep'
    model = (folder / 'Model.kt').read_text()
    body = ['package xyz.waozi.sleep', 'import androidx.room.*',
            'import kotlinx.coroutines.flow.Flow', 'import kotlin.coroutines.Continuation',
            'import kotlin.coroutines.EmptyCoroutineContext', 'import kotlin.coroutines.startCoroutine']
    for table in schema['entities']:
        name = table['tableName']
        text = (folder / 'Dreams.kt').read_text() if name == 'Dream' else model
        # Isolate the persisted constructor, excluding alarm scheduling methods.
        match = re.search(r'@Entity\s+data class ' + re.escape(name) +
                          r'\(.*?\)(?=\s*(?:\{|: java.io.Serializable|internal fun))', text, re.S)
        if not match:
            raise ValueError(f'Missing entity {name}')
        body.append(match[0])
    body.append(model[model.index('@Dao\n'):model.index('class SleepApp')])
    body.append(HARNESS.replace('DIRECTORY', json.dumps(str(directory)).replace('$', '\\$')))
    return '\n'.join(body)


def host(directory):
    registration = directory / 'register.c'
    registration.write_text('''#include "zx/runtime.h"
void zx_sqlite_register(ZxRuntime *, void *);
void zx_native_bind(ZxRuntime *runtime) { zx_sqlite_register(runtime, NULL); }
''')
    sqlite = Path(os.environ.get('SQLITE_HOME', Path.home() / '.local/sqlite3'))
    binary = directory / 'run-room'
    subprocess.run(['cc', '-std=c11', '-D_GNU_SOURCE', '-Wall', '-Wextra', '-Werror', '-Isrc',
                    f'-I{sqlite}/include', registration, 'tests/zx-image/run-native.c',
                    'modules/sqlite/database.c', 'modules/sqlite/posix.c', 'modules/sqlite/file.c',
                    'src/zx/context.c', 'build/libzx.a', f'-L{sqlite}/lib', f'-Wl,-rpath,{sqlite}/lib',
                    '-lsqlite3', '-lm', '-ldl', '-lpthread', '-o', binary], cwd=ROOT, check=True)
    return binary


def exercise(binary, image, directory, schemas):
    path = directory / 'sleep.db'
    check = unittest.TestCase()

    def execute(expected):
        output = subprocess.check_output([binary, image], cwd=ROOT, text=True, timeout=15)
        check.assertEqual(output, expected)
        with closing(sqlite3.connect(path)) as db:
            check.assertEqual(db.execute('PRAGMA integrity_check').fetchone(), ('ok',))
            return db.execute('PRAGMA user_version').fetchone()[0], contents(db)

    version, data = execute("500\nL'été 🌙\n2\n0\n1\n3\n")
    check.assertEqual(version, 10)
    check.assertEqual(data['Night'][1], [(120, 290, '', "L'été 🌙", 4, 'tag', 0, '', ''),
                                         (300, 400, '', '', 0, '', 0, '', ''),
                                         (600, 700, '', '', 0, '', 0, '', '')])
    check.assertEqual(data['Dream'][1], [(100, 'Second')])
    check.assertEqual(execute('0\n'), (version, data))
    path.unlink()
    # Fail the second non-overlapping insert after the first has succeeded.
    with closing(sqlite3.connect(path)) as db:
        create(db, schemas[-1])
        db.execute("CREATE TRIGGER fail_save BEFORE INSERT ON Night WHEN NEW.start=600 "
                   "BEGIN SELECT RAISE(ABORT, 'second insert failed'); END")
        db.commit()
    version, rolled_back = execute("500\nL'été 🌙\nrejected\n")
    check.assertEqual(version, 10)
    check.assertEqual(rolled_back['Night'][1], [(100, 200, '', "L'été 🌙", 4, 'tag', 0, '', '')])
    for table in ('Dream', 'Wake'):
        check.assertEqual(rolled_back[table], data[table])
    path.unlink()
    for original in schemas:
        with closing(sqlite3.connect(path)) as db, closing(sqlite3.connect(':memory:')) as ref:
            create(db, original)
            seed(db, original)
            db.commit()
            create(ref, schemas[-1])
            for name, (columns, rows) in contents(db).items():
                if name == 'room_master_table':
                    continue
                names = ','.join(f'`{column[1]}`' for column in columns)
                params = ','.join('?' for _ in columns)
                ref.executemany(f'INSERT INTO `{name}` ({names}) VALUES ({params})', rows)
            expected = contents(ref)
        check.assertEqual(execute('0\n'), (10, expected), f"Upgrade from {original['version']}")
        path.unlink()
    # The duplicate column aborts the second ALTER. The first must roll back too.
    for sql in ['PRAGMA user_version=11', 'PRAGMA user_version=0',
                "UPDATE room_master_table SET identity_hash='wrong'", 'ALTER TABLE Night ADD COLUMN tags TEXT',
                'ALTER TABLE Night RENAME COLUMN note TO renamed']:
        with closing(sqlite3.connect(path)) as db:
            create(db, schemas[0])
            seed(db, schemas[0])
            db.execute(sql)
            db.commit()
            before = db.execute('PRAGMA user_version').fetchone()[0], contents(db)
        check.assertEqual(execute('rejected\n'), before, sql)
        path.unlink()
    print('Kotlin Room passed fresh writes, import rollback, reopen, 10 versions and 5 rejected upgrades')


def main(app):
    folder = app / 'schemas/xyz.waozi.sleep.SleepDb'
    schemas = [json.loads((folder / f'{v}.json').read_text())['database'] for v in range(1, 11)]
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        program = directory / 'Room.kt'
        metadata = directory / 'Schema.kt'
        image = directory / 'Room.zx'
        program.write_text(source(app, directory, schemas[-1]))
        metadata.write_text(room_schema.generate(folder))
        subprocess.run([ROOT / 'build/ziran-compile', 'source', program, metadata, '-o', image],
                       cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)), check=True, timeout=60)
        subprocess.run([ROOT / 'spec/zx-spec/build/zx01-check', image], check=True, timeout=10)
        exercise(host(directory), image, directory, schemas)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sleep', type=Path)
    main(parser.parse_args().sleep.resolve())
