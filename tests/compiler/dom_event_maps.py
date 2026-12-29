"""Compare DOM payloads and the inferred results of IndexedDB requests with pinned tsc."""
import re
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECKER = ROOT / 'node_modules/typescript-reference/lib/tsc.js'
COMPILER = ROOT / 'build/ziran-compile'

# Each expression must accept its actual type and reject an incompatible type.
FIELDS = [
    ('WindowEventMap["gamepadconnected"]', 'e.gamepad.index', 'number', 'string'),
    ('MIDIInputEventMap["statechange"]', 'e.port!.name', 'string | null', 'number'),
    ('SpeechSynthesisUtteranceEventMap["boundary"]', 'e.utterance.rate', 'number', 'boolean'),
    ('RTCPeerConnectionEventMap["track"]', 'e.receiver.track.id', 'string', 'boolean'),
    ('RTCDataChannelEventMap["error"]', 'e.error.message', 'string', 'number'),
    ('GPUDeviceEventMap["uncapturederror"]', 'e.error.message', 'string', 'number'),
    ('PaymentResponseEventMap["payerdetailchange"]', 'e.type', 'string', 'number'),
    ('AudioEncoderEventMap["dequeue"]', 'e.type', 'string', 'number'),
    ('IDBOpenDBRequestEventMap["blocked"]', 'e.newVersion', 'number | null', 'string'),
    ('IDBRequest<number>', 'e.result', 'number', 'string'),
    ('IDBRequest<string>', 'e.result', 'string', 'number'),
    ('Window', 'e.indexedDB.open("events").result.version', 'number', 'string'),
    ('IDBObjectStore', 'e.count().result', 'number', 'string'),
]


def check(source, expected):
    with tempfile.TemporaryDirectory() as folder:
        module = Path(folder) / 'events.ts'
        module.write_text(source + '\nexport function main() {}\n')
        for command in (['node', CHECKER, '--ignoreConfig', '--target', 'esnext', '--strict',
                         '--skipLibCheck', '--noEmit', '--pretty', 'false', module],
                        [COMPILER, 'check', module]):
            result = subprocess.run(command, cwd=ROOT, text=True, capture_output=True, timeout=60)
            output = result.stdout + result.stderr
            issues = re.findall(r'events\.ts(?:\((\d+),\d+\)|:(\d+):\d+): (?:error )?TS(\d+)', output)
            actual = [(int(a or b), int(code)) for a, b, code in issues]
            assert result.returncode == int(bool(expected)) and actual == expected, output[:2000]


def main():
    for invalid in [False, True]:
        source = '\n'.join(
            f'function read{i}(e: {name}) {{ const value: {bad if invalid else good} = {expr}; }}'
            for i, (name, expr, good, bad) in enumerate(FIELDS))
        check(source, [(i + 1, 2322) for i in range(len(FIELDS))] if invalid else [])
    check('''function read<T>(request: IDBRequest<T>): T { return request.result; }
function version(w: Window): number { return read(w.indexedDB.open("events")).version; }
function priority(s: TaskSignal) {
  s.addEventListener("prioritychange", (e: TaskSignalEventMap["prioritychange"]) => e.previousPriority);
}''', [])
    check('''function key(value: IDBValidKey): IDBValidKey { return [value, [1, "key"]]; }
function read<T>(request: IDBRequest<T>): T { return request.result; }
function wrong(request: IDBRequest<number>) { const invalid: string = read(request); }''', [(3, 2322)])
    check('''type IDBRequest<T> = { data: T };
function read<T>(request: IDBRequest<T>): T { return request.data; }
function local(request: IDBRequest<string>): string { return read(request); }''', [])
    print(f'PASS {len(FIELDS)} DOM payloads, invalid assignments, request inference and listeners')


if __name__ == '__main__':
    main()
