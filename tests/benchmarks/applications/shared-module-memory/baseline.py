"""Linux Workbook pair benchmark. See baseline.md for the protocol."""
import collections
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess as sp
import sys
import tomllib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
A = ROOT.parents[1] / 'kryon/workbook'
B = ROOT.parents[1] / 'waozi/werkzeug'
OUT = Path(os.environ.get('ZX_BASELINE_OUT', HERE / 'results/baseline'))
IMAGES = [A / 'build/workbook.zx', A / 'build/guest.zx', B / 'build/workbook.zx.bin']
HOST = B / 'build/werk'


def sha(data):
    return hashlib.sha256(data).hexdigest()


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def write(name, data):
    (OUT / name).write_text(json.dumps(data, indent=2, sort_keys=True) + '\n')


def compare():
    images = {p.name: p.read_bytes() for p in IMAGES}
    guest = images[IMAGES[-1].name]
    result = {}
    for name, data in images.items():
        record = result[name] = dict(sha256=sha(data), size=len(data))
        for size in (4096, 256):
            def blocks(buf):
                return collections.Counter(buf[i:i+size] for i in range(0, len(buf)-size+1, size))
            pages = blocks(guest)
            record[str(size)] = dict(complete=len(data)//size, excluded=len(data)%size,
                                     guest_blocks=pages.total(), aligned=(pages & blocks(data)).total(),
                                     anywhere=sum(n for block, n in pages.items() if block in data))
    return result


def revision(folder):
    def git(*args):
        return sp.check_output(['git', *args], cwd=folder)
    scope = ['src', 'tools', 'Makefile', 'ziran'] if folder == ROOT else ['.']
    diff = git('diff', '--binary', '--ignore-submodules=dirty', 'HEAD', '--', *scope,
               ':(exclude)tests/benchmarks/applications/shared-module-memory')
    dirty = hashlib.sha256(diff)
    for item in git('ls-files', '-z', '--others', '--exclude-standard', '--', *scope).split(b'\0'):
        if item and (folder / os.fsdecode(item)).is_file() and not item.startswith(b'tests/benchmarks/applications/shared-module-memory/'):
            dirty.update(item + b'\0')
            dirty.update(digest(folder / os.fsdecode(item)).encode())
    return dict(head=git('rev-parse', 'HEAD').decode().strip(), dirty_sha256=dirty.hexdigest())


def sources():
    dirs = {ROOT, ROOT/'src/compiler', ROOT/'zx-runtime', ROOT/'zx-runner', A, B, B.parent/'taskmgr', B.parent/'entity', B.parent/'auth', A.parent/'clock'}
    for app in list(dirs):
        if (app/'ziran.toml').exists():
            for name in tomllib.loads((app/'ziran.toml').read_text()).get('dependencies', {}):
                if name.startswith('ziran/'):
                    dirs.add(ROOT/'modules'/name.split('/')[1])
    return {str(d.relative_to(ROOT.parents[1])): revision(d) for d in sorted(dirs)}


def prepare():
    if not (OUT/'before.json').exists():
        write('before.json', compare())
    write('sources.json', sources())
    write('compiler.json', {'sha256': digest(ROOT/'build/ziran-compile')})


def pilot_inputs():
    write('pilot-inputs.json', dict(sources=sources(),
          binaries={p.name: digest(p) for p in [HOST, ROOT/'build/ziran-compile',
                    ROOT/'build/ziran-ui', ROOT/'ziran', *IMAGES]}))


def verify():
    versions = {}
    for command in ['cc --version', 'make --version', 'python3 --version', 'ssconvert --version']:
        versions[command] = sp.check_output(command.split(), stderr=sp.STDOUT, text=True).splitlines()[0]
    for pkg in ['libspreadsheet-1.12', 'libgsf-1', 'libgoffice-0.10', 'librsvg-2.0']:
        versions[pkg] = sp.check_output(['pkg-config', '--modversion', pkg], text=True).strip()
    guest = IMAGES[-1].read_bytes()
    import mmap
    with HOST.open('rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as host:
        offset = host.find(guest)
        if offset < 0 or host.find(guest, offset+1) >= 0:
            raise ValueError('expected one byte-identical guest')
    current = sources()
    before = json.loads((OUT/'sources.json').read_text())
    drift = sorted(k for k in current if current[k] != before.get(k))
    write('inputs.json', dict(images=compare(), versions=versions, arch=platform.machine(),
          kernel=platform.release(), page=os.sysconf('SC_PAGE_SIZE'), hz=os.sysconf('SC_CLK_TCK'),
          commands=['../../ziran/ziran/ziran build .', 'make linux'], embedded_offset=offset,
          binaries={p.name: digest(p) for p in [HOST, ROOT/'build/ziran-compile', ROOT/'build/ziran-run', ROOT/'build/ziran-ui', ROOT/'ziran']},
          drift=drift, changed={k: current[k] for k in drift}))
    print('embedded offset', offset, 'drift', drift)


if __name__ == '__main__':
    OUT.mkdir(parents=True, exist_ok=True)
    if sys.argv[1] == 'pilot':
        from baseline_pilot import pilot
        pilot(sys.argv[2:])
    else:
        {'prepare': prepare, 'verify': verify, 'pilot-inputs': pilot_inputs}[sys.argv[1]]()
