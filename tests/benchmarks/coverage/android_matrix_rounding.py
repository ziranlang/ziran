"""Compare two actual compiler builds on the same Android matrix callers."""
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
import rs_vectors
import value_classes as values


def compile_batch(folder):
    digest = zx.sdk.sha256_of
    inputs = [ROOT / 'build/ziran-compile', Path(__file__).resolve(), Path(rs_vectors.__file__), Path(values.__file__),
              Path(zx.__file__), *(ROOT / 'src/compiler/frontends/java' / name for name in
                                  ('parser.c', 'rs_matrices.h', 'numeric.c'))]
    hashes = {str(p.relative_to(ROOT)): digest(p) for p in inputs}
    folder.mkdir()
    probes = values.build(folder, rs_vectors.generate_matrices)['probes']
    images = {}
    for name, probe in probes.items():
        path = folder / (name + '.java')
        image = zx.compile_image(folder, path)
        if zx.run_image(image) != probe['output'].encode():
            raise ValueError('ZX differs from pinned Android for ' + name)
        images[name] = dict(image=digest(image), caller=digest(path), output=sha256(probe['output'].encode()).hexdigest())
    if any(digest(ROOT / name) != value for name, value in hashes.items()):
        raise ValueError('Compiler or caller inputs changed during generation')
    return dict(inputs=hashes, images=images)


def compare(baseline, root):
    digest = zx.sdk.sha256_of
    before = json.loads((baseline / 'before.json').read_text())
    after = compile_batch(root / 'after')
    worker, counter, entry = (root / filename for filename in ('portable.mjs', 'counter.mjs', 'count.js'))
    entry.write_text(COUNTER.replace('@ROOT@', str(ROOT)))
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker, entry, counter] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        freezeWorker(base, entry, counter);
        ''', ROOT, worker, entry, counter], cwd=ROOT, check=True)
    for name, row in after['images'].items():
        rows = [before['images'][name], row]
        paths = [folder / (name + '.zx') for folder in (baseline, root / 'after')]
        for item, path in zip(rows, paths):
            if item['caller'] != row['caller'] or item['output'] != row['output'] or item['image'] != digest(path):
                raise ValueError('Mismatched image, caller or reference output')
            profile = subprocess.run(['node', counter, path], check=True, capture_output=True, timeout=30)
            if sha256(profile.stdout).hexdigest() != row['output']:
                raise ValueError('Instrumented output changed')
            calls = json.loads(profile.stderr)
            item.update(frames=sum(calls.values()), java_f32=calls.get('java_f32', 0), samples_ns=[])
        for i in range(10):
            for idx in (i % 2, 1 - i % 2):
                start = perf_counter_ns()
                actual = subprocess.check_output(['node', worker, paths[idx]], timeout=30)
                elapsed = perf_counter_ns() - start
                if sha256(actual).hexdigest() != row['output']:
                    raise ValueError('Portable output changed')
                if i:
                    rows[idx]['samples_ns'].append(elapsed)
        for item in rows:
            item['median_ns'] = median(item['samples_ns'])
        print(name, [(item['median_ns'], item['java_f32']) for item in rows], flush=True)
    return dict(host=platform.platform(), node=subprocess.check_output(['node', '-v'], text=True).strip(),
                sdk=zx.sdk.load_pin()['sha256'], source=zx.SHA256, worker=digest(worker), counter=digest(counter),
                metric='Portable launch to exit with stdout, alternating order, one warmup. Frames counted separately.',
                before=before, after=after)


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
