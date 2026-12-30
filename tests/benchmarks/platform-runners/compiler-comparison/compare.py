"""Linux single-core C99 build and launch comparison. Run in the SDK root."""
import hashlib
import json
import os
from pathlib import Path
import resource
import runpy
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
HOST = ROOT / 'build/ziran-compile'
READER = ROOT / 'spec/zx-spec/build/zx01-check'
# One earlier state of the C99 test. All compilers accept it.
FIXTURE = ROOT / 'tests/benchmarks/platform-runners/compiler-comparison/fixture.c'
CHECKER = ROOT / 'spec/zx-spec/tests/wire-framing.c'
# Ziran writes an image, and Ziran ZX does so running as an image itself. Ziran cc writes a
# Linux program, as the others do.
IMAGES = ['Ziran', 'Ziran ZX']
TOOLS = ['Ziran', 'Ziran cc', 'TCC', 'FTLC', 'Clang', 'GCC',
         'Ziran ZX', 'Ziran cc O2', 'Clang O2', 'GCC O2', 'FTLC O2']


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def timed(command, env):
    with tempfile.TemporaryFile() as out, tempfile.TemporaryFile() as err:
        start = time.perf_counter_ns()
        proc = subprocess.Popen(command, stdout=out, stderr=err, env=env, cwd=ROOT)
        _, status, usage = os.wait4(proc.pid, 0)
        wall = (time.perf_counter_ns() - start) / 1e6
        proc.returncode = os.waitstatus_to_exitcode(status)
        err.seek(0)
        if proc.returncode:
            raise RuntimeError(err.read(600).decode(errors='replace'))
        out.seek(0)
        return dict(ms=round(wall, 4), cpu_ms=round(1000 * (usage.ru_utime + usage.ru_stime), 4),
                    rss_kib=usage.ru_maxrss), out.read()


def bootstrap(work, env, rebuild=False):
    tool = runpy.run_path(str(ROOT / 'src/compiler/tools/bootstrap.py'))
    sources = tool['sources']()
    args = [*sources, *tool['portable_options'](), '--target', 'zx']
    guest = work / 'compiler.zx'
    image = work / 'rebuilt.zx' if rebuild else guest
    prefix = [HOST, 'run', guest, '--'] if rebuild else [HOST]
    row, _ = timed([*prefix, 'build', *args, '-o', image], env)
    timed([READER, image], env)
    row.update(files=len(sources), bytes=image.stat().st_size, sha256=digest(image), host=digest(HOST))
    print(row, flush=True)
    if rebuild and digest(guest) != row['sha256']:
        raise RuntimeError('self-compiled image differs')
    (work / ('rebuild.json' if rebuild else 'bootstrap.json')).write_text(json.dumps(row))


def command(tool, source, dest, guest):
    if tool in IMAGES:
        prefix = [HOST] if tool == 'Ziran' else [HOST, 'run', guest, '--']
        return [*prefix, 'build', source, '-Ispec/zx-spec/src', '--target', 'zx', '-o', dest]
    flags = {'FTLC': ['-j', '1', '-O0'], 'FTLC O2': ['-j', '1', '-O2'], 'TCC': []}.get(tool, ['-O2' if tool.endswith('O2') else '-O0'])
    program = [HOST, 'cc', '-j', '1'] if tool.startswith('Ziran cc') else [tool.split()[0].lower()]
    return [*program, '-std=c99', *flags, '-Ispec/zx-spec/src', source, '-o', dest]


def call_chain(chain, count):
    lines = ['#include <stdio.h>', 'volatile unsigned seed = 17u;']
    x = 17
    for i in range(count):
        lines.append(f'unsigned f{i}(unsigned x) {{ return (x ^ {i}u) * 33u + {2*i+1}u; }}')
        x = ((x ^ i) * 33 + 2*i+1) & 0xffffffff
    lines += ['int main(void) {', '  unsigned x = seed;']
    lines += [f'  x = f{i}(x);' for i in range(count)]
    lines += ['  printf("%u\\n", x);', '  return 0;', '}']
    chain.write_text('\n'.join(lines) + '\n')
    return chain, f'{x}\n'.encode()


def inputs(work):
    yield 'fixture', FIXTURE, b'c99-frontend many 55 4 one 4\n'
    loop = work / 'loop.c'
    loop.write_text('''#include <stdio.h>
volatile unsigned seed = 17u;
int main(void) {
  unsigned x = seed;
  for (unsigned i = 0; i < 500000u; i++) {
    x = x * 1664525u + 1013904223u;
    x ^= x >> 13;
  }
  printf("%u\\n", x);
  return 0;
}
''')
    x = 17
    for _ in range(500000):
        x = (x * 1664525 + 1013904223) & 0xffffffff
        x ^= x >> 13
    yield 'loop', loop, f'{x}\n'.encode()
    yield 'chain', *call_chain(work / 'chain.c', 128)
    yield 'checker', CHECKER, None


def compare(work, target, env):
    guest = work / 'compiler.zx'
    if not guest.exists():
        bootstrap(work, env)
    meta = json.loads((work / 'bootstrap.json').read_text())
    assert digest(HOST) == meta['host'] and digest(guest) == meta['sha256']
    data = dict(bootstrap=meta, cpu=sorted(os.sched_getaffinity(0)), cases={}, load=os.getloadavg())
    for label, source, expected in inputs(work):
        results = {k: [] for k in TOOLS}
        data['cases'][label] = dict(sha256=digest(source), lines=len(source.read_text().splitlines()),
                                    expected=expected.decode().strip() if expected else None, results=results)
        zx_hash = None
        for r in range(len(TOOLS)):
            for tool in TOOLS[r:] + TOOLS[:r]:
                zx = tool in IMAGES
                with tempfile.TemporaryDirectory(dir=work) as folder:
                    path = Path(folder) / ('out.zx' if zx else 'out')
                    local = dict(env, XDG_CACHE_HOME=folder)
                    build, _ = timed(command(tool, source, path, guest), local)
                    row = dict(build=build, bytes=path.stat().st_size, sha256=digest(path))
                    if zx:
                        timed([READER, path], local)
                        if zx_hash is None:
                            zx_hash = row['sha256']
                        if row['sha256'] != zx_hash:
                            raise ValueError(f'{label} ZX mismatch for {tool}')
                    if expected:
                        row['run'], actual = timed([HOST, 'run', path] if zx else [path], local)
                        if actual != expected:
                            raise ValueError((label, tool, actual, expected))
                    results[tool].append(row)
            print(label, r + 1, flush=True)
            if digest(HOST) != meta['host'] or digest(source) != data['cases'][label]['sha256']:
                raise RuntimeError('input changed')
            (work / 'progress.json').write_text(json.dumps(data))
    data['load_end'] = os.getloadavg()
    with target.open('x') as f:
        json.dump(data, f, indent=2)
        f.write('\n')


if __name__ == '__main__':
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_COMPILER_PROFILE='0')
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(tmp)
        compare(work, Path(sys.argv[1]), dict(env, XDG_CACHE_HOME=str(work)))
