"""Measure portable span construction and reads at zero, 256 and 1024 iterations."""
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
import spans


def measure(root):
    script = Path(__file__).resolve()
    receipt = script.with_name('android-aosp-spans.json')
    digest = zx.sdk.sha256_of
    inputs = [script, receipt, script.with_name('android_text_offsets.py'), ROOT / 'build/ziran-compile',
              ROOT / 'src/compiler/shared/jvm/constants.bin',
              *(Path(module.__file__) for module in (cost, cost.values, zx, spans)),
              *(ROOT / 'src/compiler/frontends/java' / name for name in (
                  'parser.c', 'android_styles.h', 'android_speech.h',
                  'android_float_geometry.h', 'numeric.c'))]
    hashes = {str(path.relative_to(ROOT)): digest(path) for path in inputs}
    worker, counter, entry = (root / filename for filename in ('portable.mjs', 'counter.mjs', 'count.js'))
    entry.write_text(COUNTER.replace('@ROOT@', str(ROOT)))
    subprocess.run(['node', '--input-type=module', '-e', '''
        import {freezeWorker} from './tests/coverage/freeze.ts';
        const [base, worker, entry, counter] = process.argv.slice(1);
        freezeWorker(base, base + '/tests/coverage/portable.ts', worker);
        freezeWorker(base, entry, counter);
        ''', ROOT, worker, entry, counter], cwd=ROOT, check=True)
    report = json.loads(receipt.read_text())
    artifacts = report['artifacts']
    if digest(worker) != artifacts['worker'] or hashes['build/ziran-compile'] != artifacts['compiler']:
        raise ValueError('Compiler or portable worker changed since the span capture')
    suite = SimpleNamespace(__name__=spans.__name__, generate=spans.generate_styles)
    runs = cost.capture(root, worker, counter, suite, 'i', 256)
    for name, rows in runs.items():
        expected = report['probes'][name]['output'].encode()
        if rows['workload']['output'] != sha256(expected).hexdigest():
            raise ValueError('Span output differs from the four-executor measurement')
    changed = [name for name, value in hashes.items() if digest(ROOT / name) != value]
    if changed:
        raise ValueError(f'Span inputs changed during measurement: {changed}')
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
