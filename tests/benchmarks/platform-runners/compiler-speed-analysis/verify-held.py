"""Check the final compiler against the diagnostic capture's original module inputs."""
import hashlib
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
cold = runpy.run_path(str(HERE / 'measure-cold.py'))
root, compiler, digest = (cold[k] for k in ('root', 'compiler', 'digest'))
# These modules changed between the experiment and the production rebuild.
REVISIONS = [
    (root.parents[1] / 'waozi/habits', 'b39c6de30c5aa094da50b3984f72623e07ade84f', ['list/window.ts']),
    (root / 'modules/react', 'bbd214f634348284656288e565d19743b1a9f313', ['native_lists.h']),
    (root / 'modules/javascript', 'c529d69537828d94b186d0984ce76247b1324317',
     ['common.h', 'date.c', 'disposable.h', 'iterator.c', 'promise.c', 'regexp.c', 'typed-array-methods.c']),
]


def verify(source, overlays):
    with tempfile.TemporaryDirectory(dir=os.environ.get('TMPDIR')) as tmp:
        env = dict(os.environ, ZIRAN_ROOT=str(root), BUILD_DIR=str(compiler.parent),
                   XDG_CACHE_HOME=tmp, ZIRAN_C99_CACHE='0', ZIRAN_COMPILER_PROFILE='0',
                   MAKEFLAGS='-j1', ZIRAN_BUILD_JOBS='1', OMP_NUM_THREADS='1')
        image = Path(tmp) / 'app.zx'
        subprocess.run([compiler, 'install'], cwd=source.parent, env=env, check=True,
                       stdout=subprocess.DEVNULL, timeout=180)
        deps = Path('ziran/projects') / hashlib.sha256(os.fsencode(root)).hexdigest() / 'dependencies'
        home = Path(os.environ.get('XDG_CACHE_HOME') or Path.home() / '.cache')
        for include in (home / deps).glob('*/zx-reference-*.inc'):
            target = Path(tmp) / deps / include.parent.name / include.name
            target.parent.mkdir(parents=True, exist_ok=True)
            target.symlink_to(include)
        command = [compiler, 'build', source, '--target', 'zx', '-o', image, '--overlay-stdin']
        binary = digest(compiler)
        run = subprocess.run(command, cwd=source.parent, env=dict(env, ZIRAN_COMPILER_PROFILE='1'),
                             capture_output=True, input=json.dumps(overlays).encode(), timeout=180)
        if run.returncode:
            raise RuntimeError(run.stderr[-1200:])
        profile, = [json.loads(line) for line in run.stderr.splitlines() if line.startswith(b'{"compiler_profile":')]
        subprocess.run([compiler, 'inspect', image], cwd=root, env=env, check=True,
                       stdout=subprocess.DEVNULL, timeout=60)
        if digest(compiler) != binary:
            raise RuntimeError('compiler changed while building or inspecting')
        return dict(source=str(source), sha256=digest(image), size=image.stat().st_size, profile=profile,
                    compiler_sha256=binary, operand_control=env.get('ZIRAN_OPERAND_CONTROL'))


def main():
    baseline = json.loads((HERE / 'held-pairs.json').read_text())
    output = Path(sys.argv[1])
    if output.exists() or not baseline['valid']:
        raise ValueError('require a new output path and validated diagnostic capture')
    overlays, identities = {}, {}
    for repo, revision, files in REVISIONS:
        for name in files:
            data = subprocess.check_output(['git', 'show', f'{revision}:{name}'], cwd=repo)
            path = str(repo / name)
            overlays[path] = data.decode()
            identities[path] = dict(revision=revision, sha256=hashlib.sha256(data).hexdigest())
    rows = []
    for name, expected in {r['source']: r['sha256'] for r in baseline['rows']}.items():
        source = Path(name)
        for path in (source, source.parent / 'ziran.lock', source.parent / 'ziran.toml'):
            if baseline['inputs'][str(path)] != digest(path):
                raise RuntimeError(f'changed input {path}')
        row = verify(source, overlays)
        row['matched'] = row['sha256'] == expected and not row['profile']['incomplete']
        rows.append(row)
        print(name, row['matched'], row['sha256'], flush=True)
    valid = all(row['matched'] for row in rows)
    with output.open('x') as stream:
        json.dump(dict(valid=valid, overlays=identities, rows=rows,
                       held_types_sha256=digest(root / 'src/compiler/semantics/checking/held_types.h')),
                  stream, separators=(',', ':'))
        stream.write('\n')
    if not valid:
        raise RuntimeError('compiler or image changed')


if __name__ == '__main__':
    main()
