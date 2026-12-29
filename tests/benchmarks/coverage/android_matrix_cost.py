"""Pair each measured RenderScript matrix and packing caller with zero and quadruple work."""
import json
from pathlib import Path
import platform
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace

import android_portable_cost as cost
from android_text_offsets import COUNTER, ROOT, zx
import rs_vectors


def measured_callers(archive, platform):
    sources, probes = rs_vectors.generate(archive, platform)
    return sources, {name: row for name, row in probes.items() if not name.startswith('RenderVectors')}


def measure(root):
    digest = zx.sdk.sha256_of
    receipt = Path(__file__).resolve().with_name('android-aosp-rs_vectors.json')
    inputs = [Path(__file__).resolve(), receipt, Path(cost.__file__), Path(rs_vectors.__file__),
              Path(cost.values.__file__), Path(zx.__file__), Path(cost.__file__).with_name('android_text_offsets.py'),
              ROOT / 'build/ziran-compile', *(ROOT / 'src/compiler/frontends/java' / name for name in
                                           ('numeric.c', 'parser.c', 'rs_matrices.h', 'rs_vectors.h', 'rs_field_packer.h'))]
    hashes = {str(path.relative_to(ROOT)): digest(path) for path in inputs}
    worker, counter, entry = (root / filename for filename in ('portable.mjs', 'counter.mjs', 'count.js'))
    entry.write_text(COUNTER.replace('@ROOT@', str(ROOT)))
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker, entry, counter] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        freezeWorker(base, entry, counter);
        ''', ROOT, worker, entry, counter], cwd=ROOT, check=True)
    # Use the suite's receipt for caller validation, omitting its vector-only
    # callers because those have no exercise loop.
    suite = SimpleNamespace(__name__=rs_vectors.__name__, generate=measured_callers)
    artifacts = json.loads(receipt.read_text())['artifacts']
    if digest(worker) != artifacts['worker'] or hashes['build/ziran-compile'] != artifacts['compiler']:
        raise ValueError('RenderScript compiler or portable worker changed since the four-executor capture')
    runs = cost.capture(root, worker, counter, suite, 'i', 64)
    if any(digest(ROOT / name) != value for name, value in hashes.items()):
        raise ValueError('RenderScript profile inputs changed during measurement')
    return dict(inputs=hashes, host=platform.platform(), node=subprocess.check_output(['node', '-v'], text=True).strip(),
                sdk=zx.sdk.load_pin()['sha256'], source=zx.SHA256, worker=digest(worker), counter=digest(counter),
                metric='Portable launch to exit with stdout, rotating order, one warmup. Frames counted separately.',
                runs=runs)


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp).resolve())
    with Path(sys.argv[1]).open('x') as stream:
        json.dump(result, stream, indent=2)
        stream.write('\n')
