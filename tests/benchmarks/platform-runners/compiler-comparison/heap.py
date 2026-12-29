"""Measure guest heap activity separately from the timed compiler comparisons."""
import csv
import json
import os
from pathlib import Path
import sys
import tempfile

from compare import HOST, READER, ROOT, call_chain, command, digest, timed


def main(previous, current, target):
    images = {'reference-guest': previous.resolve(), 'guest': current.resolve()}
    files = dict(images, host=HOST, runner=ROOT / 'build/ziran-run')
    hashes = {key: digest(path) for key, path in files.items()}
    with tempfile.TemporaryDirectory() as folder:
        work = Path(folder)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_HOT_CODE='0',
                   ZIRAN_COMPILER_PROFILE='0', XDG_CACHE_HOME=folder)
        source, expected = call_chain(work / 'calls-2048.c', 2048)
        data = dict(sha256=hashes, source=digest(source), heap={}, calls={})
        for key, image in images.items():
            profile = work / (key + '.json')
            calls = work / (key + '.tsv')
            dest = work / (key + '.zx')
            timed(command('Ziran ZX', source, dest, image),
                  dict(env, ZIRAN_HEAP_PROFILE=str(profile), ZIRAN_EXECUTION_PROFILE=str(calls)))
            timed([READER, dest], env)
            _, output = timed([HOST, 'run', dest], env)
            if output != expected or data.setdefault('image', digest(dest)) != digest(dest):
                raise RuntimeError(f'{key} produced a different program')
            data['heap'][key] = json.loads(profile.read_text())
            with calls.open() as stream:
                rows = list(csv.DictReader(stream, delimiter='\t'))
            counts = {name: sum(int(row[name]) for row in rows)
                      for name in ('interpreted', 'compiled')}
            if counts['compiled'] or not counts['interpreted']:
                raise RuntimeError(f'{key} expected interpreted execution')
            data['calls'][key] = counts
            print(key, data['heap'][key], counts, flush=True)
    if hashes != {key: digest(path) for key, path in files.items()}:
        raise RuntimeError('compiler changed during run')
    with target.open('x') as out:
        json.dump(data, out, indent=2)
        out.write('\n')


if __name__ == '__main__':
    main(*map(Path, sys.argv[1:]))
