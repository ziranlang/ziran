"""Compare the two Android Half callers at zero, normal and quadruple loop counts."""
from hashlib import sha256
import json
from pathlib import Path
import platform
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace

import android_portable_cost as cost
from android_text_offsets import COUNTER, ROOT, zx
import float_geometry


def measure(root):
    digest = zx.sdk.sha256_of
    script = Path(__file__).resolve()
    receipt = script.with_name('android-aosp-float_geometry.json')
    inputs = [script, receipt, script.with_name('android_text_offsets.py'), ROOT / 'build/ziran-compile',
              *(Path(module.__file__) for module in (cost, cost.values, zx, float_geometry)),
              *(ROOT / 'src/compiler/frontends/java' / name for name in (
                  'android_half.h', 'android_sdk.h', 'android_float_geometry.h', 'builders.h', 'numeric.c', 'parser.c'))]
    hashes = {str(path.relative_to(ROOT)): digest(path) for path in inputs}
    worker, counter, entry = (root / filename for filename in ('portable.mjs', 'counter.mjs', 'count.js'))
    entry.write_text(COUNTER.replace('@ROOT@', str(ROOT)))
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker, entry, counter] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        freezeWorker(base, entry, counter);
        ''', ROOT, worker, entry, counter], cwd=ROOT, check=True)
    half = SimpleNamespace(__name__=float_geometry.__name__, generate=float_geometry.generate_half)
    runs = cost.capture(root, worker, counter, half, 'i', 256)
    report = json.loads(receipt.read_text())
    # The frozen SDK and the working SDK give numeric.c different entry-relative
    # module paths. Match the Java bytes (checked by capture) and JVM output,
    # and retain each build's own image hashes.
    for name, rows in runs.items():
        expected = report['probes'][name]['output'].encode()
        if rows['workload']['output'] != sha256(expected).hexdigest():
            raise ValueError('Half output differs from the four-executor measurement')
    changed = [name for name, value in hashes.items() if digest(ROOT / name) != value]
    if changed:
        raise ValueError(f'Half profile inputs changed during measurement: {changed}')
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
