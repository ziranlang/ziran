"""Alternate two Java frontend builds on the verified Health Connect workloads."""
from hashlib import sha256
import json
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

from android_text_offsets import COUNTER, ROOT, zx
from android_goal_cost import record_callers
import value_classes as values


CASES = ('RateSamples', 'UnitSamples', 'SleepStages', 'ExerciseLaps', 'ExerciseSegments', 'ExerciseRouteLocations')
COST = Path(__file__).resolve().with_name('android-goal-cost.json')
DIGEST = zx.sdk.sha256_of


def compile_batch(folder):
    # The cost receipt already includes the SDK/JVM output hash at every bound.
    # Recheck those hashes and the Java input bytes for each build.
    cost = json.loads(COST.read_text())
    inputs = [*cost['inputs'], str(COST.relative_to(ROOT)), str(Path(__file__).resolve().relative_to(ROOT))]
    hashes = {key: DIGEST(ROOT / key) for key in inputs}
    folder.mkdir()
    images = {}
    with TemporaryDirectory() as tmp:
        root = Path(tmp).resolve() / 'health_units'
        root.mkdir()
        probes = values.build(root, record_callers)
        if probes['source_sha256'] != cost['source'] or probes['sdk_sha256'] != cost['sdk']:
            raise ValueError('Android pin changed')
        for name in CASES:
            path = root / (name + '.java')
            original = path.read_text()
            if original.count('i < 256') != 1:
                raise ValueError('Unexpected loop for ' + name)
            for row in cost['runs'][name].values():
                count = row['iterations']
                key = f'{name}-{count}'
                path.write_text(original.replace('i < 256', f'i < {count}'))
                if DIGEST(path) != row['caller']:
                    raise ValueError('Caller mismatch for ' + key)
                if count == 256 and sha256(probes['probes'][name]['output'].encode()).hexdigest() != row['output']:
                    raise ValueError('Android source result changed for ' + name)
                image = zx.compile_image(root, path).rename(folder / (key + '.zx'))
                if sha256(zx.run_image(image)).hexdigest() != row['output']:
                    raise ValueError('ZX differs from Android for ' + key)
                images[key] = dict(caller=row['caller'], output=row['output'], image=DIGEST(image), bytes=image.stat().st_size)
    if any(DIGEST(ROOT / key) != value for key, value in hashes.items()):
        raise ValueError('Inputs changed while compiling Health Connect callers')
    return dict(inputs=hashes, images=images)


def compare(baseline, root):
    before = json.loads((baseline / 'before.json').read_text())
    after = compile_batch(root / 'after')
    if before['inputs'].keys() != after['inputs'].keys() or before['images'].keys() != after['images'].keys():
        raise ValueError('Different input or image sets')
    changed = {key for key, value in before['inputs'].items() if after['inputs'][key] != value}
    allowed = {'src/compiler/frontends/java/' + name for name in (
        'parser.c', 'calendar.h', 'health_exercises.h', 'health_samples.h', 'health_units.h',
        'health_goals.h', 'wrappers.h')}
    if 'build/ziran-compile' not in changed or changed - allowed - {'build/ziran-compile'}:
        raise ValueError(f'Unexpected compiler inputs: {changed}')
    worker, counter, entry = (root / filename for filename in ('portable.mjs', 'counter.mjs', 'count.js'))
    entry.write_text(COUNTER.replace('@ROOT@', str(ROOT)))
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker, entry, counter] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        freezeWorker(base, entry, counter);
        ''', ROOT, worker, entry, counter], cwd=ROOT, check=True)
    frozen = DIGEST(worker), DIGEST(counter)
    for key, new in after['images'].items():
        old = before['images'][key]
        if any(old[k] != new[k] for k in ('caller', 'output')):
            raise ValueError('Input or output mismatch for ' + key)
        paths = [folder / (key + '.zx') for folder in (baseline, root / 'after')]
        rows = [old, new]
        for row, path in zip(rows, paths):
            if DIGEST(path) != row['image']:
                raise ValueError('Unexpected image for ' + key)
            probe = subprocess.run(['node', counter, path], capture_output=True, check=True, timeout=30)
            if sha256(probe.stdout).hexdigest() != row['output']:
                raise ValueError('Counter output differs for ' + key)
            counts = json.loads(probe.stderr)
            row.update(frames=sum(counts.values()), samples_ns=[])
        for i in range(14):
            for idx in (i % 2, 1 - i % 2):
                start = perf_counter_ns()
                actual = subprocess.check_output(['node', worker, paths[idx]], timeout=30)
                elapsed = perf_counter_ns() - start
                if sha256(actual).hexdigest() != new['output']:
                    raise ValueError('Portable output differs for ' + key)
                if i >= 2:
                    rows[idx]['samples_ns'].append(elapsed)
        for row, path in zip(rows, paths):
            if DIGEST(path) != row['image']:
                raise ValueError('Image changed during timing')
            row['median_ns'] = median(row['samples_ns'])
        savings = [a - b for a, b in zip(old['samples_ns'], new['samples_ns'], strict=True)]
        new.update(median_saved_ns=median(savings), faster_pairs=sum(t > 0 for t in savings))
        print(key, [(r['median_ns'], r['frames']) for r in rows], new['faster_pairs'], flush=True)
    if frozen != (DIGEST(worker), DIGEST(counter)):
        raise ValueError('Worker changed during timing')
    return dict(host=platform.platform(), node=subprocess.check_output(['node', '-v'], text=True).strip(),
                worker=frozen[0], counter=frozen[1], before=before, after=after,
                metric='Portable launch to exit with stdout. Two warmup pairs, twelve alternating pairs. '
                       'Positive paired savings mean faster launches. Frames counted separately.')


if __name__ == '__main__':
    baseline = Path(sys.argv[1]).resolve()
    if len(sys.argv) == 2:
        result = compile_batch(baseline)
        (baseline / 'before.json').write_text(json.dumps(result))
    else:
        with TemporaryDirectory() as tmp:
            result = compare(baseline, Path(tmp).resolve())
        with Path(sys.argv[2]).open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
