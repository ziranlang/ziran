"""Time CLI rebuilds and check each edit against an isolated source-to-ZX build."""
import argparse
import hashlib
import json
import os
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
COMPILER = ROOT / 'build/ziran-compile'
REACT = ROOT / 'examples/react/main.tsx'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def build(entry, overlay, directory):
    image = directory / 'app.zx'
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(directory),
               ZIRAN_COMPILER_PROFILE='0')
    command = [COMPILER, 'build', entry, '--target', 'zx', '-o', image]
    payload = None
    if overlay is not None:
        command.append('--overlay-stdin')
        payload = json.dumps({str(entry): overlay}).encode()
    start = time.perf_counter_ns()
    subprocess.run(command, cwd=ROOT, input=payload, env=env, check=True,
                   stdout=subprocess.PIPE, timeout=120)
    elapsed = time.perf_counter_ns() - start
    subprocess.run([COMPILER, 'inspect', image], cwd=ROOT, env=env, check=True,
                   stdout=subprocess.DEVNULL, timeout=30)
    return digest(image), elapsed / 1e6


def measure(entry, variants, workspace):
    # The output and cache persist only on the measured rebuild path. The
    # first compile primes it. Every timed edit changes the previous image.
    warm = workspace / 'warm'
    warm.mkdir()
    original = entry.read_text()
    rows = []
    previous = None
    initial = None
    for index, text in enumerate(variants):
        overlay = text if entry == REACT else None
        if overlay is None:
            entry.write_text(text)
        with tempfile.TemporaryDirectory(dir=workspace) as fresh:
            expected, cold = build(entry, overlay, Path(fresh))
        if previous == expected:
            raise RuntimeError('edit did not change the fresh image')
        if index == 0:
            initial = expected
        elif text == original and expected != initial:
            raise RuntimeError('reverting the edit changed the original image')
        actual, edited = build(entry, overlay, warm)
        repeated, unchanged = build(entry, overlay, warm)
        if actual != expected or repeated != expected:
            raise RuntimeError(f'stale or inconsistent image at edit {index}')
        rows.append(dict(sha256=expected, fresh_ms=cold, edit_ms=edited if index else None,
                         unchanged_ms=unchanged))
        previous = expected
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--runs', type=int, default=7, help='edits including a final revert')
    args = parser.parse_args()
    if args.runs < 2 or args.output.exists():
        parser.error('use at least two edits and a new output path')
    binary = digest(COMPILER)
    source = REACT.read_text()
    if source.count('#225b48') != 1:
        parser.error('the Cup function color fixture changed')
    cases = {}
    for label in ('small-c', 'react'):
        with tempfile.TemporaryDirectory(prefix='zx-edits-') as folder:
            workspace = Path(folder)
            if label == 'react':
                entry = REACT
                edits = [source.replace('#225b48', f'#{i:06x}') for i in range(1, args.runs)]
            else:
                entry = workspace / 'main.c'
                body = 'static int value(void) { return 1000000; }\nint main(void) { return value(); }\n'
                entry.write_text(body)
                edits = [body.replace('1000000', str(1000000 + i)) for i in range(1, args.runs)]
            original = entry.read_text()
            rows = measure(entry, [original, *edits, original], workspace)
            cases[label] = rows
            print(label, 'median ms', {k: round(median(r[k] for r in rows if r[k] is not None), 3)
                                       for k in ('fresh_ms', 'edit_ms', 'unchanged_ms')})
    if digest(COMPILER) != binary or REACT.read_text() != source:
        raise RuntimeError('compiler or React source changed during measurement')
    with args.output.open('x') as stream:
        json.dump(dict(compiler_sha256=binary, react_sha256=digest(REACT), cases=cases), stream, indent=2)
        stream.write('\n')


if __name__ == '__main__':
    main()
