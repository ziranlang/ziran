"""Measure the Health Connect exercise and sample callers with zero, normal and quadruple work."""
from hashlib import sha256
import json
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace

import android_portable_cost as cost
from android_text_offsets import COUNTER, ROOT, zx
import health_units


def record_callers(archive, platform):
    files, probes = health_units.generate(archive, platform)
    return files, {name: probe for name, probe in probes.items() if not name.startswith('HealthUnits')}


def measure(root):
    script = Path(__file__).resolve()
    receipt = script.with_name('android-aosp-health_units.json')
    digest = zx.sdk.sha256_of
    inputs = [script, receipt, script.with_name('android_text_offsets.py'), ROOT / 'build/ziran-compile',
              ROOT / 'modules/time/gregorian.h',
              *(Path(module.__file__) for module in (cost, cost.values, zx, health_units)),
              *(ROOT / 'src/compiler/frontends/java' / name for name in (
                  'parser.c', 'android_sdk.h', 'health_exercises.h', 'health_samples.h', 'health_goals.h',
                  'health_units.h', 'amounts.h', 'builders.h', 'calendar.c', 'calendar.h', 'wrappers.h', 'numeric.c'))]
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
        raise ValueError('Compiler or portable worker changed since the Health Connect capture')
    suite = SimpleNamespace(__name__=health_units.__name__, generate=record_callers)
    runs = cost.capture(root, worker, counter, suite, 'i', 256)
    for name, rows in runs.items():
        expected = report['probes'][name]['output'].encode()
        # As in android_half_cost.py, the frozen and working SDKs embed different
        # entry-relative paths for numeric.c and calendar.c. Keep both hashes.
        rows['workload']['four_executor_image'] = artifacts[name + '.zx']
        if rows['workload']['output'] != sha256(expected).hexdigest():
            raise ValueError('Record output differs from the four-executor measurement')
        for mode in ('workload', 'extended'):
            row = rows[mode]
            deltas = [t - base for t, base in zip(row['samples_ns'], rows['baseline']['samples_ns'], strict=True)]
            row['paired_extra_ns'] = median(deltas)
            row['paired_slower_rounds'] = sum(delta > 0 for delta in deltas)
    changed = [name for name, value in hashes.items() if digest(ROOT / name) != value]
    if changed:
        raise ValueError(f'Record inputs changed during measurement: {changed}')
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
