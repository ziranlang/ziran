#!/usr/bin/env python3
"""Exercise the SQLite port using a packaged, read-only browser snapshot."""
from pathlib import Path
import shutil
import sqlite3
import subprocess
import sys
import tempfile

from web_stock import BROWSER, COMPILER, ENV, artifacts


def check(work, packs):
    data = work / 'data'
    data.mkdir()
    database = sqlite3.connect(data / 'catalog.db')
    database.execute('CREATE TABLE items (size INTEGER)')
    source = work / 'app.ts'
    source.write_text('''import { openReadOnly } from 'ziran/sqlite/sqlite';
const db = openReadOnly('/app', 'catalog.db');
console.log('total', db.query('SELECT sum(size) AS total FROM items', [])[0].total);
db.close();
''')
    args = [COMPILER, 'build', source, '--target', 'web', '-o']
    page = work / 'offline'
    reference = work / 'reference'
    trace = work / 'trace'
    env = {k: v for k, v in ENV.items() if not k.startswith('ZIRAN_WEB_')}
    prepare = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_PREPARE_PROVIDER=str(packs),
                   ZIRAN_WEB_PREPARE_ASSETS='1')
    subprocess.run([*args, work / 'prepare/index'], env=prepare, check=True)
    offline = dict(env, PATH='', HOME=str(work), ZIRAN_WEB_STOCK=str(packs),
                   ZIRAN_WEB_ASSETS=str(data), XDG_CACHE_HOME=str(work / 'cache'))
    previous = None
    for value in [17, 25]:
        database.execute('INSERT INTO items VALUES (?)', (value,))
        database.commit()
        total = database.execute('SELECT sum(size) FROM items').fetchone()[0]
        subprocess.run([shutil.which('strace'), '-f', '-qq', '-e', 'trace=execve,execveat,connect',
                        '-o', trace, *args, page / 'index'], env=offline, check=True)
        lines = trace.read_text().splitlines()
        assert len(lines) == 1 and 'execve(' in lines[0], lines[:6]
        current = artifacts(page)
        assert len(current) == 6
        if previous:
            assert {k for k in current if current[k] != previous[k]} == {'index.js', 'index-assets.bin'}
        previous = current
        settings = dict(env, ZIRAN_WEB_ENGINE='build', ZIRAN_WEB_ASSETS=str(data))
        subprocess.run([*args, reference / 'index'], env=settings, check=True)
        assert current['index-web.zx'] == artifacts(reference)['index-web.zx']
        for folder in [page, reference]:
            subprocess.run(['node', BROWSER, folder, f'total {total}'], check=True)
        print('PASS SQLite snapshot', total, 'offline parity', flush=True)
    database.close()


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='zx-sqlite-') as work:
        check(Path(work), Path(sys.argv[1]).resolve())
