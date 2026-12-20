"""Build isolated control and experiment hosts against the execution study's pins."""
from collections import Counter
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from execution import CASES, ROOT, archive, clean, digest
from distance import inspect, pack
from size import REPORT
from storage import WORD


def build(work, basis, lock, label):
    sdk = work / label
    archive(ROOT, sdk, lock['revision'], 'src', 'tools', 'types', 'Makefile', 'VERSION', 'LICENSE')
    for path, key in [('zx-runtime', 'runtime'), ('spec/zx-spec', 'spec')]:
        archive(ROOT / path, sdk / path, lock[key]['revision'])
    archive(ROOT / 'src/compiler', sdk / 'src/compiler', basis['compilers']['after'])
    for name, revision in lock['modules'].items():
        archive(ROOT / 'modules' / name, sdk / 'modules' / name, revision)
    if label == 'packed':
        sp.run(['patch', '-p1', '--batch', '--fuzz=0', '-i', HERE / 'reader.patch'], cwd=sdk, check=True)
        for source in [HERE / 'bench-reader.h', HERE / 'bench-decode.h',
                       *(HERE.parent / 'packed' / f'packed.{ext}' for ext in ('h', 'c'))]:
            shutil.copyfile(source, sdk / 'src' / source.name)
    shutil.copyfile(HERE / 'probe.c', sdk / 'probe.c')
    os.environ['ZIRAN_ROOT'] = str(sdk)
    make = 'probe:\n\t$(CC) $(CFLAGS) -Isrc $(LDFLAGS) -o build/probe probe.c ' \
           '$(filter-out src/zx/main.c,$(ZX_LAUNCH)) $(ZX_POSIX_HOST) -lm\n'
    (sdk / 'build').mkdir(exist_ok=True)
    sp.run(['make', '-s', '-j1', '-f', 'Makefile', '-f', '-', 'probe', 'build/ziran-ui'],
           cwd=sdk, check=True, text=True, input=make)


def prepare(previous, work):
    clean()
    work.mkdir()
    (work / 'scratch').mkdir()
    os.environ.update(TMPDIR=str(work / 'scratch'), XDG_CACHE_HOME=str(work / 'cache'))
    basis = json.loads((HERE.parent / 'execution.json').read_bytes())
    lock = json.loads((previous / 'lock.json').read_bytes())
    if lock != basis['inputs']:
        raise ValueError('Different execution study inputs')
    for mode in ('packed', 'control'):
        print('Building', mode, flush=True)
        build(work, basis, lock, mode)
    images = {key: (previous / 'sdk/build' / f'{key}-after.zx', row['after']['image'])
              for key, row in basis['cases'].items()}
    for group in json.loads(REPORT.read_bytes()).values():
        for name, fingerprint in group['inputs'].items():
            path = ROOT / name
            key = path.parent.name if path.stem == 'index-web' else path.stem
            images[key] = (path, fingerprint)
    metadata = {}
    for key, (source, fingerprint) in images.items():
        data, functions = inspect(previous / 'sdk/build/after', source, fingerprint)
        packed = pack(data, functions, True, Counter())
        # Reject this representation on all ordinary readers. Never write it as a .zx.
        WORD.pack_into(packed, 12, 0xffffffff)
        (work / 'control' / f'{key}.bin').write_bytes(data)
        (work / 'packed' / f'{key}.bin').write_bytes(packed)
        metadata[key] = dict(original=digest(data), candidate=digest(packed),
                             sizes=[len(data), len(packed)], run=key in CASES and key != 'counter')
        print(key, len(data), len(packed), flush=True)
    (work / 'inputs.json').write_text(json.dumps(metadata, indent=2) + '\n')


if __name__ == '__main__':
    prepare(*(Path(arg).resolve() for arg in sys.argv[1:]))
