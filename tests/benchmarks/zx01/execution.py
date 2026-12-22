"""Compare two immutable ZX01 compilers on one pinned SDK and Linux host."""
import ctypes
import gzip
import hashlib
import json
import math
import mmap
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess as sp
import sys
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
REVS = {'before': 'd60a7f261eef427cb3ab6ca4acfcb5268abe5df8',
        'after': 'f5c28ba27f720a6074f99fbe801846f47999bb0d'}
CASES = {'words': 'tests/benchmarks/typed/words.c',
         'div': 'tests/benchmarks/typed/signed-div.c',
         'edges': 'tests/benchmarks/typed/edges.js',
         'math': 'tests/zx-image/js-math-consumer.ts',
         'counter': 'examples/counter.tsx'}


def archive(repo, dest, rev, *paths):
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryFile() as stream:
        sp.run(['git', '-C', repo, 'archive', rev, *paths], stdout=stream, check=True)
        stream.seek(0)
        sp.run(['tar', '-xf', '-', '-C', dest], stdin=stream, check=True)


def prepare(work):
    work.mkdir()
    sdk = work / 'sdk'
    compiler = ROOT / 'src/compiler'
    lock = json.loads(sp.check_output(['git', '-C', compiler, 'show', REVS['after'] + ':sdk.lock.json']))
    rev = lock['revision']
    archive(ROOT, sdk, rev, 'src', 'tools', 'types', 'Makefile', 'VERSION', 'LICENSE',
            'tests/benchmarks/typed', 'tests/zx-image', 'examples/counter.tsx')
    for path, key in [('zx-runtime', 'runtime'), ('spec/zx-spec', 'spec')]:
        archive(ROOT / path, sdk / path, lock[key]['revision'])
    for name in ('host', 'graphics', 'three', 'avif'):
        lock['modules'][name] = sp.check_output(['git', '-C', ROOT, 'rev-parse',
                                                  rev + ':modules/' + name], text=True).strip()
    for name, sha in lock['modules'].items():
        archive(ROOT / 'modules' / name, sdk / 'modules' / name, sha)
    (work / 'lock.json').write_text(json.dumps(lock))
    for label, sha in REVS.items():
        dest = sdk / 'src/compiler'
        if dest.exists():
            shutil.rmtree(dest)
        archive(compiler, dest, sha)
        sp.run(['make', '-j1', 'build/ziran-compile'], cwd=sdk, check=True)
        (sdk / 'build/ziran-compile').rename(sdk / 'build' / label)
    sp.run(['make', '-j1', 'build/zx-core', 'build/ziran-ui'], cwd=sdk, check=True)


def clean():
    for key in list(os.environ):
        if key.startswith('ZIRAN_') or key in ('BUILD_DIR', 'DISPLAY', 'WAYLAND_DISPLAY',
                                              'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS', 'MAKEFLAGS'):
            del os.environ[key]
    os.environ.update(HARMONY_DESKTOP_RECOVERY='0', ZIRAN_COMPILER_JOBS='1', LC_ALL='C')


def probe(sdk):
    shutil.copyfile(HERE / 'phases.c', sdk / 'build/phases.c')
    sp.run(['make', '-j1', '-f', 'Makefile', '-f', '-', 'phases'], cwd=sdk, check=True,
           text=True, input='phases:\n\t$(CC) $(CFLAGS) -Isrc $(LDFLAGS) -o build/phases '
                            'build/phases.c $(filter-out src/zx/main.c,$(ZX_LAUNCH)) $(ZX_POSIX_HOST) -lm\n')


def digest(data):
    return hashlib.sha256(data).hexdigest()


def references(sdk):
    import runpy
    typed = sdk / 'tests/benchmarks/typed'
    sp.run(['cc', '-std=c99', '-O2', typed / 'words.c', '-o', 'build/reference'], check=True)
    edges = (typed / 'edges.js').read_text().replace('import { print } from "ziran";',
                                                   'const print = console.log;')
    return {'words': sp.check_output(['build/reference']),
            'div': runpy.run_path(str(typed / 'run.py'))['signed_div_reference'](),
            'edges': sp.check_output(['node', '--input-type=module'], input=(edges+'\nmain();').encode()),
            'math': b'43\n', 'counter': b''}


def encode(sdk, expected):
    stats = {}
    for name, source in CASES.items():
        row = stats[name] = {'path': source, 'source': digest(Path(source).read_bytes())}
        if name != 'counter':
            row.update(stdout=digest(expected[name]), lines=len(expected[name].splitlines()))
        for label in REVS:
            compiler = sdk / 'build' / label
            image = Path('build') / f'{name}-{label}.zx'
            sp.run([compiler, 'encode', source, '-o', image], check=True)
            info = json.loads(sp.check_output([compiler, 'inspect', image, '--details']))
            registers = [f['registers'] for f in info['functionTable']]
            data = image.read_bytes()
            row[label] = dict(raw=len(data), gzip=len(gzip.compress(data, 6, mtime=0)),
                              peak=max(registers), total=sum(registers), image=digest(data))
            if name != 'counter' and sp.check_output(['build/zx-core', image], timeout=90) != expected[name]:
                raise ValueError(f'{image}: zx-core output differs from reference')
            with image.open('rb') as stream:
                os.fsync(stream.fileno())
        print(name, row['before']['raw'], row['after']['raw'], flush=True)
    return stats


def setup(work):
    sdk = work / 'sdk'
    os.chdir(sdk)
    os.environ.update(ZIRAN_ROOT=str(sdk), ZIRAN_APPS_ROOT=str(work / 'apps'))
    return sdk


def condition(image, warm):
    # Change only the private image's page residency, never global caches.
    with image.open('rb') as stream:
        fd = stream.fileno()
        for _ in range(20):
            if warm:
                stream.seek(0)
                stream.read()
            else:
                os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED)
            with mmap.mmap(fd, 0, access=mmap.ACCESS_COPY) as buf:
                pages = (len(buf) + mmap.PAGESIZE - 1) // mmap.PAGESIZE
                vec = (ctypes.c_ubyte * pages)()
                addr = ctypes.addressof(ctypes.c_char.from_buffer(buf))
                if ctypes.CDLL(None).mincore(ctypes.c_void_p(addr), ctypes.c_size_t(len(buf)), vec):
                    raise RuntimeError('mincore failed')
                if all((flag & 1) == warm for flag in vec):
                    return
            time.sleep(.005)
    raise RuntimeError(f'{image}: unable to establish cache state warm={warm}')


def counter(display, image, frames=None):
    from Xlib import X
    from Xlib.ext import xtest
    root = display.screen().root
    xtest.fake_input(display, X.MotionNotify, x=750, y=550)
    display.sync()
    start = time.monotonic_ns()
    app = sp.Popen(['build/ziran-ui', image], stdout=sp.DEVNULL)
    try:
        window = None
        observed = []
        for i in range(2):
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline:
                if app.poll() is not None:
                    raise RuntimeError(f'counter exited {app.returncode}')
                if window is None:
                    window = next((w for w in root.query_tree().children if w.get_wm_name() == 'counter'
                                   and w.get_attributes().map_state == X.IsViewable), None)
                if window:
                    if frames is None:
                        time.sleep(.15)
                    pixels = window.get_image(10, 10, 130, 38, X.ZPixmap, 0xffffffff).data
                    frame = digest(pixels)
                    if frames is None or frame == frames[i]:
                        break
                time.sleep(.0005)
            else:
                raise TimeoutError(f'{image}: missing counter frame {i}')
            observed.append(frame)
            if not i:
                ready = time.monotonic_ns()
                initial = pixels
                pos = window.get_geometry()
                click = time.monotonic_ns()
                xtest.fake_input(display, X.MotionNotify, x=pos.x+36, y=pos.y+60)
                xtest.fake_input(display, X.ButtonPress, 1)
                xtest.fake_input(display, X.ButtonRelease, 1)
                display.sync()
        updated = time.monotonic_ns()
        if initial == pixels or max(initial[::4]) < 200:
            raise ValueError('empty or unchanged counter label')
        if frames is None:
            for i, data in enumerate((initial, pixels)):
                Path(f'../label-{i}.raw').write_bytes(data)
        return observed, {'ready': ready-start, 'click': updated-click}
    finally:
        app.terminate()
        try:
            app.wait(timeout=3)
        except sp.TimeoutExpired:
            app.kill()
            app.wait()
        display.sync()


def sample(display, frames, name, label, warm, expected):
    image = Path('build') / f'{name}-{label}.zx'
    condition(image, warm)
    start = time.monotonic_ns()
    p = sp.run(['build/phases', image], capture_output=True, check=True, timeout=60)
    opened, loaded, ready = map(int, p.stderr.split())
    if p.stdout != expected:
        raise ValueError(f'{image}: timed output mismatch')
    row = {'load': loaded-opened}
    if name == 'counter':
        condition(image, warm)
        row.update(counter(display, image, frames)[1])
    else:
        row.update(run=ready-loaded, ready=ready-start)
    return row


def measure(work, pairs):
    from Xlib.display import Display
    if '/xvfb-run.' not in os.environ.get('XAUTHORITY', ''):
        raise RuntimeError('private Xvfb required')
    sdk = setup(work)
    expected = references(sdk)
    os.sched_setaffinity(0, {min(os.sched_getaffinity(0))})
    display = Display()
    frames, _ = counter(display, Path('build/counter-before.zx'))
    (work / 'frames.json').write_text(json.dumps(frames))
    with (work / f'rows-{pairs}.jsonl').open('x') as out:
        for i in range(pairs):
            for j, name in enumerate(CASES):
                for warm in (False, True):
                    state = warm ^ bool((i+j) % 2)
                    labels = list(REVS)
                    if (i//2+j+state) % 2:
                        labels.reverse()
                    row = {k: sample(display, frames, name, k, state, expected[name]) for k in labels}
                    print(json.dumps(dict(pair=i, name=name, warm=state, **row)), file=out, flush=True)
            print('pair', i+1, flush=True)
    display.close()


def summarize(work, pairs):
    stats = json.loads((work / 'stats.json').read_text())
    rows = [json.loads(line) for line in (work / f'rows-{pairs}.jsonl').read_text().splitlines()]
    # Invert the two-sided sign test for the median paired difference.
    trim = max(k for k in range(pairs // 2) if
               40 * sum(math.comb(pairs, i) for i in range(k)) <= 2**pairs)
    for name, item in stats.items():
        for warm in (False, True):
            group = [r for r in rows if r['name'] == name and r['warm'] == warm]
            if [r['pair'] for r in group] != list(range(pairs)):
                raise ValueError('incomplete pairs')
            timings = item['warm' if warm else 'cold'] = {}
            for phase in group[0]['before']:
                a, b = ([r[k][phase] for r in group] for k in REVS)
                diff = sorted(y-x for x, y in zip(a, b))
                timings[phase] = [round(n/1000, 2) for n in (
                    statistics.median(a), statistics.median(b), statistics.median(diff),
                    diff[trim], diff[-1-trim])]
    cpu = next(line.split(':', 1)[1].strip() for line in Path('/proc/cpuinfo').read_text().splitlines()
               if line.startswith('model name'))
    result = dict(compilers=REVS, inputs=json.loads((work / 'lock.json').read_text()),
                  cpu=cpu, linux=platform.release(), python=platform.python_version(),
                  cc=sp.check_output(['cc', '--version'], text=True).splitlines()[0],
                  node=sp.check_output(['node', '--version'], text=True).strip(),
                  labels=json.loads((work / 'frames.json').read_text()), pairs=pairs,
                  microseconds=['before', 'after', 'paired median', '95% lower', '95% upper'],
                  cases=stats)
    (work / f'results-{pairs}.json').write_text(json.dumps(result, indent=2)+'\n')


if __name__ == '__main__':
    mode, folder, *args = sys.argv[1:]
    work = Path(folder).resolve()
    if mode == '_private':
        measure(work, int(args[0]))
    else:
        clean()
        if mode == 'prepare':
            prepare(work)
            sdk = setup(work)
            stats = encode(sdk, references(sdk))
            (work / 'stats.json').write_text(json.dumps(stats))
            probe(sdk)
        elif mode in ('run', 'summarize'):
            pairs = int(args[0])
            if pairs < 8 or pairs % 4:
                raise SystemExit('use a multiple of four, at least eight pairs')
            if mode == 'run':
                sp.run([ROOT / 'tools/private-display', '-s', '-screen 0 800x600x24 -nolisten tcp', sys.executable,
                        __file__, '_private', work, str(pairs)], check=True)
            summarize(work, pairs)
        else:
            raise SystemExit('expected prepare, run or summarize')
