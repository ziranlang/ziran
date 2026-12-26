"""Pair a pinned word-format host with the committed production host on identical graphs."""
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from execution import ROOT, archive, clean, digest

# The execution study also built these SDK modules for its native host.
HOST_MODULES = ('host', 'graphics', 'three', 'avif')
PROBE = ('probe:\n\t$(CC) $(CFLAGS) -Isrc $(LDFLAGS) -o build/probe probe.c '
         '$(filter-out src/zx/main.c,$(ZX_LAUNCH)) $(ZX_POSIX_HOST) -lm\n')


def pinned(revision, path):
    return sp.check_output(['git', '-C', ROOT, 'rev-parse', f'{revision}:{path}'], text=True).strip()


def build_production(work, revision):
    """Archive one committed SDK revision and exactly the repositories it pins."""
    sdk = work / 'production'
    archive(ROOT, sdk, revision, 'src', 'tools', 'types', 'Makefile', 'VERSION', 'LICENSE')
    pins = {path: pinned(revision, path) for path in ('zx-runtime', 'spec/zx-spec', 'src/compiler')}
    if (sdk / 'src/zx/main.c').is_symlink():
        pins['zx-runner'] = pinned(revision, 'zx-runner')
    for path, sha in pins.items():
        archive(ROOT / path, sdk / path, sha)
    lock = json.loads(sp.check_output(['git', '-C', ROOT / 'src/compiler', 'show',
                                       pins['src/compiler'] + ':sdk.lock.json']))
    modules = {name: pinned(revision, 'modules/' + name)
               for name in sorted({*lock['modules'], *HOST_MODULES})}
    for name, sha in modules.items():
        archive(ROOT / 'modules' / name, sdk / 'modules' / name, sha)
    shutil.copyfile(HERE / 'probe.c', sdk / 'probe.c')
    (sdk / 'build').mkdir(exist_ok=True)
    sp.run(['make', '-s', '-j1', '-f', 'Makefile', '-f', '-', 'probe', 'build/ziran-ui'],
           cwd=sdk, check=True, text=True, input=PROBE, env=dict(os.environ, ZIRAN_ROOT=str(sdk)))
    commit = sp.check_output(['git', '-C', ROOT, 'rev-parse', revision], text=True).strip()
    return dict(revision=commit, pins=pins, modules=modules)


def prepare(execution, baseline, work, revision):
    clean()
    work.mkdir()
    (work / 'scratch').mkdir()
    os.environ.update(TMPDIR=str(work / 'scratch'), XDG_CACHE_HOME=str(work / 'cache'))
    images = json.loads((baseline / 'inputs.json').read_bytes())
    for name, info in images.items():
        if digest((baseline / 'control' / f'{name}.bin').read_bytes()) != info['original']:
            raise ValueError(f'Baseline input changed: {name}')
    print('Copying the pinned control host', flush=True)
    shutil.copytree(baseline / 'control', work / 'control', symlinks=True)
    shutil.copytree(baseline / 'apps', work / 'apps', symlinks=True)
    print('Building production', revision, flush=True)
    production = build_production(work, revision)
    recode = work / 'scratch/recode'
    sp.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-pedantic',
            f'-I{work / "production/src"}', HERE / 'recode.c', '-o', recode], check=True)
    # The compiler that wrote the historical graphs also reports their functions.
    historical = execution / 'sdk/build/after'
    environment = dict(os.environ, ZIRAN_ROOT=str(execution / 'sdk'))
    metadata = {}
    for name, info in images.items():
        source = work / 'control' / f'{name}.bin'
        named = work / 'scratch' / f'{name}.zx'  # The historical inspector requires .zx.
        named.symlink_to(source)
        table = json.loads(sp.check_output([historical, 'inspect', named, '--details'],
                                           env=environment))
        if table['format'] != 'ZX01' or table['sha256'] != info['original']:
            raise ValueError(f'Historical inspection changed: {name}')
        ranges = ''.join(f'{f["offset"]} {f["size"]}\n' for f in table['functionTable'])
        target = work / 'production' / f'{name}.bin'
        sp.run([recode, source, target], input=ranges, text=True, check=True)
        data = target.read_bytes()
        row = dict(original=info['original'], production=digest(data),
                   sizes=[source.stat().st_size, len(data)], run=info['run'])
        candidate = info.get('candidate')
        if candidate:
            # The design study wrote the same bytes behind a rejection marker.
            marked = bytearray(data)
            struct.pack_into('<I', marked, 12, 0xffffffff)
            row['same_as_candidate'] = digest(marked) == candidate
        metadata[name] = row
        print(name, *row['sizes'], flush=True)
    (work / 'inputs.json').write_text(json.dumps(
        dict(baseline=str(baseline), production=production, images=metadata), indent=2) + '\n')


if __name__ == '__main__':
    if len(sys.argv) not in (4, 5):
        raise SystemExit('usage: prepare.py EXECUTION BASELINE WORK [SDK-REVISION]')
    execution, baseline, work = (Path(folder).resolve() for folder in sys.argv[1:4])
    prepare(execution, baseline, work, sys.argv[4] if len(sys.argv) == 5 else 'HEAD')
