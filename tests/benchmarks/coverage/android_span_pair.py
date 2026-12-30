"""Compare two builds of the Java span frontend on one portable worker."""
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
import spans
import value_classes as values


CASES = {'SpanSelection': 64, 'SpeechArguments': 256, 'SpeechNumbers': 256}
FRONTEND = ROOT / 'src/compiler/frontends/java'
DIGEST = zx.sdk.sha256_of


def compile_batch(folder):
    paths = [Path(__file__).resolve(), Path(__file__).with_name('android_text_offsets.py').resolve(),
             Path(spans.__file__), Path(spans.__file__).with_name('SpanSelection.java'),
             Path(zx.__file__), Path(values.__file__), ROOT / 'build/ziran-compile',
             ROOT / 'src/compiler/shared/jvm/constants.bin',
             *(FRONTEND / name for name in ('android_spans.h', 'android_speech.h', 'android_styles.h',
                                            'parser.c', 'numeric.c'))]
    hashes = {str(path.relative_to(ROOT)): DIGEST(path) for path in paths}
    folder.mkdir()
    images = {}
    with TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        probes = spans.build(root)['probes']
        jar = values.platform_jar()
        classes = root / 'classes'
        for name, normal in CASES.items():
            path = root / (name + '.java')
            original = path.read_text()
            bound = f'i < {normal}'
            if original.count(bound) != 1:
                raise ValueError('Expected one exercise loop in ' + name)
            for count in (0, normal, 8 * normal):
                key = f'{name}-{count}'
                path.write_text(original.replace(bound, f'i < {count}'))
                subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                                '-bootclasspath', jar, '-cp', jar, '-d', classes, path], check=True)
                expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, name], timeout=20)
                if (expected == probes[name]['output'].encode()) != (count == normal):
                    raise ValueError('Unexpected reference checksum for ' + key)
                image = zx.compile_image(root, path).rename(folder / (key + '.zx'))
                if zx.run_image(image) != expected:
                    raise ValueError('ZX differs from Android for ' + key)
                images[key] = dict(caller=DIGEST(path), output=sha256(expected).hexdigest(),
                                   image=DIGEST(image), image_bytes=image.stat().st_size)
    if any(DIGEST(ROOT / path) != digest for path, digest in hashes.items()):
        raise ValueError('Inputs changed during span compilation')
    return dict(inputs=hashes, images=images, sdk=DIGEST(jar), source=values.SHA256)


def compare(baseline, root):
    before = json.loads((baseline / 'before.json').read_text())
    after = compile_batch(root / 'after')
    changes = {key for key in before['inputs'] if before['inputs'][key] != after['inputs'][key]}
    if changes != {'build/ziran-compile', 'src/compiler/frontends/java/android_spans.h',
                   'src/compiler/frontends/java/android_speech.h'}:
        raise ValueError(f'Unexpected changes to measured inputs: {changes}')
    if any(before[k] != after[k] for k in ('sdk', 'source')) or before['images'].keys() != after['images'].keys():
        raise ValueError('Different SDK, sources or caller set')
    worker, counter, entry = (root / filename for filename in ('portable.mjs', 'counter.mjs', 'count.js'))
    entry.write_text(COUNTER.replace('@ROOT@', str(ROOT)))
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker, entry, counter] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        freezeWorker(base, entry, counter);
        ''', ROOT, worker, entry, counter], cwd=ROOT, check=True)
    frozen = (DIGEST(worker), DIGEST(counter))
    for name, row in after['images'].items():
        rows = [before['images'][name], row]
        paths = [folder / (name + '.zx') for folder in (baseline, root / 'after')]
        for item, path in zip(rows, paths):
            if item['caller'] != row['caller'] or item['output'] != row['output'] or item['image'] != DIGEST(path):
                raise ValueError('Mismatched caller, reference or image for ' + name)
            profile = subprocess.run(['node', counter, path], capture_output=True, check=True, timeout=30)
            if sha256(profile.stdout).hexdigest() != row['output']:
                raise ValueError('Instrumented result differs for ' + name)
            calls = json.loads(profile.stderr)
            item.update(frames=sum(calls.values()), calls={k: v for k, v in calls.items() if v > 1}, samples_ns=[])
        # Equal numbers of AB and BA launches. Never time the frame counter.
        for i in range(14):
            for idx in (i % 2, 1 - i % 2):
                start = perf_counter_ns()
                actual = subprocess.check_output(['node', worker, paths[idx]], timeout=30)
                elapsed = perf_counter_ns() - start
                if sha256(actual).hexdigest() != row['output']:
                    raise ValueError('Portable result differs from Android for ' + name)
                if i >= 2:
                    rows[idx]['samples_ns'].append(elapsed)
        for item, path in zip(rows, paths):
            if item['image'] != DIGEST(path):
                raise ValueError('Image changed during timing')
            item['median_ns'] = median(item['samples_ns'])
        delta = [a - b for a, b in zip(rows[0]['samples_ns'], row['samples_ns'])]
        row['median_saved_ns'] = median(delta)
        row['faster_pairs'] = sum(d > 0 for d in delta)
        print(name, [(r['median_ns'], r['frames']) for r in rows], row['faster_pairs'], flush=True)
    if frozen != (DIGEST(worker), DIGEST(counter)):
        raise ValueError('Portable worker changed')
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
