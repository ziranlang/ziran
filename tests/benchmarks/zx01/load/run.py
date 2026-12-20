"""Compare the pinned loader with a benchmark-only packed build on Linux."""
import json
import math
import os
from pathlib import Path
import statistics
import subprocess as sp
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from execution import clean, condition, counter, digest

LABELS = ('control', 'packed')


def probe(folder, name, mode, expected):
    action = 'run' if expected else 'load'
    p = sp.run(['build/probe', f'{name}.bin', mode, action], cwd=folder,
               capture_output=True, timeout=60)
    if p.returncode or (digest(p.stdout) != expected if expected else p.stdout):
        raise RuntimeError(f'{folder.name} {name} {mode} exited {p.returncode}. '
                           f'Stdout {digest(p.stdout)}, stderr {p.stderr[-400:]!r}')
    load, run, rss = map(int, p.stderr.split())
    result = {'load_ns': load, 'peak_kib': rss}
    if expected:
        result.update(run_ns=run, total_ns=load + run)
    return result


def verify(work, images, basis):
    for name, info in images.items():
        output = basis['cases'][name]['stdout'] if info['run'] else None
        for label, key in zip(LABELS, ('original', 'candidate')):
            root = work / label
            if digest((root / f'{name}.bin').read_bytes()) != info[key]:
                raise ValueError(f'{name} {label} input changed')
            for mode in ('eager', 'resident'):
                probe(root, name, mode, output)
        print('Checked', name, 'execution' if output else 'load only', flush=True)
    for label, other in (LABELS, LABELS[::-1]):
        rejected = sp.run(['build/probe', work / other / 'counter.bin', 'eager', 'load'],
                          cwd=work / label, capture_output=True, timeout=10)
        reason = b'unsupported features' if label == 'control' else b'packed benchmark marker'
        if rejected.returncode == 0 or reason not in rejected.stderr:
            raise ValueError(f'Unexpected handling of cross-input by {label}: {rejected.stderr!r}')
    print('Both hosts rejected the other representation by its feature word.', flush=True)


def measure(work, images, basis, pairs):
    from Xlib.display import Display
    if '/xvfb-run.' not in os.environ.get('XAUTHORITY', ''):
        raise RuntimeError('private Xvfb required')
    os.sched_setaffinity(0, {min(os.sched_getaffinity(0))})
    display = Display()
    with (work / f'rows-{pairs}.jsonl').open('x') as out:
        for i in range(pairs):
            for j, (name, info) in enumerate(images.items()):
                output = basis['cases'][name]['stdout'] if info['run'] else None
                for mode in ('eager', 'resident', 'screen') if name == 'counter' else ('eager', 'resident'):
                    for state in (False, True):
                        warm = state ^ bool((i + j) % 2)
                        row = dict(pair=i, name=name, mode=mode, warm=warm)
                        order = LABELS if (i // 2 + j + warm) % 2 else LABELS[::-1]
                        for label in order:
                            root = work / label
                            os.chdir(root)
                            os.environ.update(ZIRAN_ROOT=str(root), ZIRAN_APPS_ROOT=str(work / 'apps'))
                            image = root / f'{name}.bin'
                            condition(image, warm)
                            if mode == 'screen':
                                _, times = counter(display, image, basis['labels'])
                                row[label] = {k + '_ns': v for k, v in times.items()}
                            else:
                                row[label] = probe(root, name, mode, output)
                        print(json.dumps(row), file=out, flush=True)
            print(f'{i + 1}/{pairs} pairs', flush=True)
    display.close()


def summarize(work, images, pairs):
    groups = {}
    with (work / f'rows-{pairs}.jsonl').open() as stream:
        for line in stream:
            row = json.loads(line)
            key = '/'.join((row['name'], row['mode'], 'warm' if row['warm'] else 'cold'))
            groups.setdefault(key, []).append(row)
    if len(groups) != 4 * len(images) + 2:
        raise ValueError('Missing group')
    trim = max(k for k in range(pairs // 2) if 40 * sum(math.comb(pairs, i) for i in range(k)) <= 2**pairs)
    stats = {}
    for key, rows in groups.items():
        if [r['pair'] for r in rows] != list(range(pairs)) or sum(list(r)[-1] == 'packed' for r in rows) != pairs // 2:
            raise ValueError('Unbalanced trial order')
        metrics = stats[key] = {}
        for kind in rows[0]['control']:
            left, right = ([r[label][kind] for r in rows] for label in LABELS)
            diff = sorted(b - a for a, b in zip(left, right))
            metrics[kind] = [statistics.median(t) for t in (left, right, diff)] + [diff[trim], diff[-1 - trim]]
    result = {'pairs': pairs, 'inputs': images, 'measurements': stats}
    (work / f'medians-{pairs}.json').write_text(json.dumps(result, indent=2) + '\n')
    print(pairs * len(stats), 'paired comparisons across', len(stats), 'groups')


if __name__ == '__main__':
    action, path, *rest = sys.argv[1:]
    work = Path(path).resolve()
    images = json.loads((work / 'inputs.json').read_bytes())
    basis = json.loads((HERE.parent / 'execution.json').read_bytes())
    if action != '_private':
        clean()
        os.environ['TMPDIR'] = str(work / 'scratch')
    if action == 'check':
        verify(work, images, basis)
    elif action in ('run', '_private', 'summarize'):
        pairs = int(rest[0])
        if pairs < 8 or pairs % 4:
            raise ValueError('at least eight pairs, a multiple of four')
        if action == '_private':
            measure(work, images, basis, pairs)
        else:
            if action == 'run':
                sp.run(['xvfb-run', '-a', '-s', '-screen 0 800x600x24 -nolisten tcp',
                        sys.executable, '-B', __file__, '_private', work, str(pairs)], check=True)
            summarize(work, images, pairs)
    else:
        raise ValueError('expected check, run or summarize')
