"""Global identity across native modules and inside a dedicated worker."""
from pathlib import Path
from tempfile import TemporaryDirectory

from js_json_adapter import compare, run


COMMAND = '''import { read } from './read.mjs';
const g = globalThis;
console.log(g === globalThis.globalThis, typeof window, typeof document, typeof self);
const key = 'Array';
console.log(g[key] === Array, g.setTimeout === setTimeout);
const d = Object.getOwnPropertyDescriptor(g, 'globalThis');
console.log(d.writable, d.configurable, d.enumerable);
g.sharedValue = 42;
console.log(sharedValue, read());
delete g.sharedValue;
console.log(typeof sharedValue);
g.globalThis = 17;
console.log(globalThis === 17);
delete g.globalThis;
console.log('globalThis' in g);
'''

WORKER = '''const script = `
  self.marker = 17;
  postMessage([typeof self, self === globalThis, globalThis.marker,
    typeof window, typeof document].join(','));
`;
const url = URL.createObjectURL(new Blob([script], {type:'text/javascript'}));
const worker = new Worker(url);
worker.onmessage = e => {
  console.log(e.data);
  worker.terminate();
  URL.revokeObjectURL(url);
};
'''


def main():
    with TemporaryDirectory(prefix='agent-globals-') as directory:
        work = Path(directory)
        entry = work / 'main.mjs'
        image = work / 'main.zx'
        native = work / 'native'
        entry.write_text(WORKER)
        run('build/ziran-compile', 'source', entry, '-o', image)
        compare('worker', run('build/ziran-run', image, timeout=30),
                'object,true,17,undefined,undefined\n')
        entry.write_text(COMMAND)
        (work / 'read.mjs').write_text('export function read(){return globalThis.sharedValue;}\n')
        expected = run('node', entry)
        run('build/ziran-compile', 'build', entry, '-o', image)
        compare('command', run('build/ziran-run', image), expected)
        run('build/ziran-compile', 'build', image, '--target', 'native', '-o', native)
        compare('native', run(native), expected)
        typed = work / 'typed.ts'
        typed.write_text('console.log(typeof globalThis, globalThis.globalThis === globalThis);')
        run('build/ziran-compile', 'build', typed, '-o', image)
        run('build/ziran-compile', 'build', image, '--target', 'native', '-o', native)
        compare('typed native', run(native), 'object true\n')
    print('PASS worker scope, Node and native global identity, descriptors and writes')


if __name__ == '__main__':
    main()
