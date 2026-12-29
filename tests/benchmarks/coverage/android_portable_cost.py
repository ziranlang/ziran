"""Measure the extra portable work in the Android geometry and sparse array probes."""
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
import float_geometry
import sparse_objects
import value_classes as values


def capture(root, worker, counter, module, variable, iterations):
    loop = f'{variable} < {iterations}'
    directory = root / module.__name__
    directory.mkdir()
    probes = values.build(directory, module.generate)['probes']
    jar = values.platform_jar()
    classes = directory / 'classes'
    digest = zx.sdk.sha256_of
    receipt = Path(__file__).with_name(f'android-aosp-{module.__name__}.json')
    artifacts = json.loads(receipt.read_text())['artifacts']
    results = {}
    for name, probe in probes.items():
        path = directory / (name + '.java')
        source = path.read_text()
        if source.count(loop) != 1:
            raise ValueError('Expected one exercise loop in ' + name)
        if digest(path) != artifacts[name + '.java']:
            raise ValueError('Caller changed since four-executor measurement')
        rows = {}
        commands = []
        for mode, count in [('baseline', 0), ('workload', iterations), ('extended', iterations * 4)]:
            # Retain all of main, including output, errors and the call to exercise().
            path.write_text(source.replace(loop, f'{variable} < {count}'))
            subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                            '-bootclasspath', jar, '-cp', jar, '-d', classes, path], check=True)
            expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, name], timeout=20)
            if (expected == probe['output'].encode()) != (mode == 'workload'):
                raise ValueError('Unexpected exercise result for ' + name)
            image = zx.compile_image(directory, path).rename(directory / f'{name}-{mode}.zx')
            profile = subprocess.run(['node', counter, image], capture_output=True, timeout=30, check=True)
            if profile.stdout != expected:
                raise ValueError('Instrumented output differs for ' + name)
            calls = json.loads(profile.stderr)
            rows[mode] = dict(iterations=count, caller=digest(path), image=digest(image), image_bytes=image.stat().st_size,
                              output=sha256(expected).hexdigest(), frames=sum(calls.values()),
                              calls={key: n for key, n in calls.items() if n > 1}, samples_ns=[])
            commands.append((mode, image, expected))
        for round_index in range(10):
            for mode, image, expected in commands:
                start = perf_counter_ns()
                actual = subprocess.check_output(['node', worker, image], timeout=30)
                elapsed = perf_counter_ns() - start
                if actual != expected:
                    raise ValueError('Portable output differs for ' + name)
                if round_index:
                    rows[mode]['samples_ns'].append(elapsed)
            commands.append(commands.pop(0))
        for row in rows.values():
            row['median_ns'] = median(row['samples_ns'])
        results[name] = rows
        print(name, [(row['median_ns'], row['frames']) for row in rows.values()], flush=True)
    return results


def measure(root):
    digest = zx.sdk.sha256_of
    inputs = [Path(__file__).resolve(), Path(__file__).with_name('android_text_offsets.py').resolve(),
              ROOT / 'build/ziran-compile',
              *(ROOT / 'src/compiler/frontends/java' / name for name in (
                  'numeric.c', 'parser.c', 'android_geometry.h', 'android_float_geometry.h',
                  'android_sparse.h', 'android_sparse_objects.h')),
              *(Path(module.__file__) for module in (float_geometry, float_geometry.geometry, sparse_objects, values, zx))]
    hashes = {str(path.relative_to(ROOT)): digest(path) for path in inputs}
    worker = root / 'portable.mjs'
    counter = root / 'counter.mjs'
    entry = root / 'count.js'
    entry.write_text(COUNTER.replace('@ROOT@', str(ROOT)))
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker, entry, counter] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        freezeWorker(base, entry, counter);
        ''', ROOT, worker, entry, counter], cwd=ROOT, check=True)
    runs = capture(root, worker, counter, float_geometry, 'i', 256)
    runs.update(capture(root, worker, counter, sparse_objects, 'round', 16))
    if any(digest(ROOT / name) != value for name, value in hashes.items()):
        raise ValueError('Inputs changed during measurement')
    return dict(inputs=hashes, host=platform.platform(), node=subprocess.check_output(['node', '-v'], text=True).strip(),
                sdk=zx.sdk.load_pin()['sha256'], source=zx.SHA256, worker=digest(worker), counter=digest(counter),
                metric='Portable launch to exit with stdout, rotating order, one warmup. Frames counted separately.',
                runs=runs)


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp).resolve())
    if len(sys.argv) == 2:
        with Path(sys.argv[1]).open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
