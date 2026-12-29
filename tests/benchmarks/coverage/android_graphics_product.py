"""Pair two builds of the same OpenGL and Matrix44 callers on ZX and portable."""
from hashlib import sha256
import json
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

from android_text_offsets import ROOT, zx
import float_geometry
import value_classes as values

CALLERS = ('GraphicsMatrix', 'GraphicsMatrix44')


def build(folder):
    folder.mkdir()
    digest = zx.sdk.sha256_of
    paths = [Path(__file__).resolve(), ROOT / 'build/ziran-compile', Path(zx.__file__), Path(values.__file__),
             Path(float_geometry.__file__), Path(float_geometry.geometry.__file__),
             *(ROOT / 'src/compiler/frontends/java' / name for name in
               ('android_geometry.h', 'android_gl_matrix.h', 'android_matrix44.h', 'numeric.c', 'parser.c'))]
    inputs = {str(path.relative_to(ROOT)): digest(path) for path in paths}
    report = values.build(folder, float_geometry.generate)
    images = {}
    for name in CALLERS:
        caller = folder / (name + '.java')
        image = zx.compile_image(folder, caller)
        expected = report['probes'][name]['output'].encode()
        if zx.run_image(image) != expected:
            raise ValueError('ZX disagrees with Android for ' + name)
        images[name] = dict(caller=digest(caller), image=digest(image), output=sha256(expected).hexdigest())
    if any(digest(ROOT / name) != value for name, value in inputs.items()):
        raise ValueError('Build inputs changed')
    return dict(inputs=inputs, sdk=report['sdk_sha256'], source=report['source_sha256'], images=images)


def measure(baseline, root):
    digest = zx.sdk.sha256_of
    before = json.loads((baseline / 'before.json').read_text())
    after = build(root / 'after')
    if before['source'] != after['source'] or before['sdk'] != after['sdk']:
        raise ValueError('Android pins changed')
    changes = {key for key in before['inputs'] if before['inputs'][key] != after['inputs'][key]}
    if changes != {'build/ziran-compile', 'src/compiler/frontends/java/android_gl_matrix.h'}:
        raise ValueError(f'Unexpected inputs changed: {changes}')
    worker = root / 'portable.mjs'
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        ''', ROOT, worker], cwd=ROOT, check=True)
    runner = ROOT / 'build/ziran-run'
    runner_hash = digest(runner)
    for name in CALLERS:
        rows = [before['images'][name], after['images'][name]]
        paths = [folder / (name + '.zx') for folder in (baseline, root / 'after')]
        for row, path in zip(rows, paths):
            if row['caller'] != rows[0]['caller'] or row['output'] != rows[0]['output'] or digest(path) != row['image']:
                raise ValueError('Mismatched caller, output or image')
        for target, prefix in [('zx', [runner]), ('portable', ['node', worker])]:
            samples = [[], []]
            for round_index in range(10):
                for i in (round_index % 2, 1 - round_index % 2):
                    start = perf_counter_ns()
                    output = subprocess.check_output([*prefix, paths[i]], timeout=30)
                    elapsed = perf_counter_ns() - start
                    if sha256(output).hexdigest() != rows[i]['output']:
                        raise ValueError(f'{target} output changed for {name}')
                    if round_index:
                        samples[i].append(elapsed)
            for row, times in zip(rows, samples):
                row[target] = dict(samples_ns=times, median_ns=median(times))
            print(name, target, [median(times) for times in samples], flush=True)
    if digest(runner) != runner_hash:
        raise ValueError('Runner changed during timing')
    return dict(host=platform.platform(), node=subprocess.check_output(['node', '-v'], text=True).strip(),
                worker=digest(worker), runner=runner_hash, before=before, after=after,
                metric='Launch to exit with stdout, alternating builds, one warmup and nine measured pairs per target')


if __name__ == '__main__':
    baseline = Path(sys.argv[1]).resolve()
    if len(sys.argv) == 2:
        result = build(baseline)
        (baseline / 'before.json').write_text(json.dumps(result))
    else:
        with TemporaryDirectory() as tmp:
            result = measure(baseline, Path(tmp).resolve())
        with Path(sys.argv[2]).open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
