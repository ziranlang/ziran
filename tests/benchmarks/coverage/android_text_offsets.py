"""Profile the portable Cursor probe separately from normal launch-to-exit timings."""
from hashlib import sha256
import json
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/coverage/android/aosp'))
import test_text_boundaries as edges
import text_boundaries as boundaries
import text_utils as zx


# Count actual frame entries in a separate worker. Timed launches use the
# ordinary coverage worker and the unmodified image, including process startup.
COUNTER = '''import {Runtime} from "@ROOT@/src/platform/web/runtime.ts";
const counts = new Map();
const execute = Runtime.prototype.executeFrame;
Runtime.prototype.executeFrame = function(id, ...args) {
  const name = this.program.strings[this.program.functions[id].name];
  counts.set(name, (counts.get(name) ?? 0) + 1);
  return execute.call(this, id, ...args);
};
await import("@ROOT@/tests/coverage/portable.ts");
console.error(JSON.stringify(Object.fromEntries(counts)));
'''


def measure(root):
    digest = zx.sdk.sha256_of
    inputs = [Path(__file__).resolve(), Path(boundaries.__file__), Path(edges.__file__), ROOT / 'build/ziran-compile',
              *(ROOT / 'src/compiler/frontends/java' / name for name in ('android_text.h', 'java_text.h', 'parser.c'))]
    hashes = {str(path.relative_to(ROOT)): digest(path) for path in inputs}
    probe = boundaries.build(root)['probes']['Cursor']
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
    classes = root / 'classes'
    jar = zx.sdk.resolve_jar(zx.sdk.load_pin())
    runs = {}
    for passes in (0, 128, 1024, 'edges'):
        name = 'OffsetEdges' if passes == 'edges' else 'Cursor'
        caller = root / (name + '.java')
        source = edges.EDGES if passes == 'edges' else boundaries.CALLER.replace('pass < 128', f'pass < {passes}')
        caller.write_text(source)
        subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                        '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
        expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, name], timeout=20)
        if passes == 128 and expected != probe['output'].encode() or passes == 'edges' and len(expected.splitlines()) != 309:
            raise ValueError('Unexpected Android cursor reference')
        image = zx.compile_image(root, caller)
        profile = subprocess.run(['node', counter, image], capture_output=True, timeout=30)
        if profile.returncode or profile.stdout != expected:
            raise ValueError(profile.stderr[:1000])
        calls = json.loads(profile.stderr)
        samples = []
        for i in range(10):
            start = perf_counter_ns()
            result = subprocess.check_output(['node', worker, image], timeout=30)
            elapsed = perf_counter_ns() - start
            if result != expected:
                raise ValueError('Portable result disagrees with Android')
            if i:
                samples.append(elapsed)
        runs[passes] = dict(caller=digest(caller), image=digest(image), output=sha256(expected).hexdigest(),
                            lines=len(expected.splitlines()), frames=sum(calls.values()),
                            calls={key: n for key, n in calls.items() if n > 1}, samples_ns=samples, median_ns=median(samples))
        print(passes, median(samples), runs[passes]['frames'], runs[passes]['calls'] if passes == 128 else '', flush=True)
    if any(digest(ROOT / name) != value for name, value in hashes.items()):
        raise ValueError('Inputs changed during measurement')
    return dict(inputs=hashes, host=platform.platform(), node=subprocess.check_output(['node', '-v'], text=True).strip(),
                sdk=zx.sdk.load_pin()['sha256'], source=zx.SHA256, worker=digest(worker),
                metric='Portable launch to exit with stdout, one warmup. Frame counts collected separately.', runs=runs)


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp).resolve())
    if len(sys.argv) == 2:
        with Path(sys.argv[1]).open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
