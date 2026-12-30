#!/usr/bin/env python3
"""Measure fresh and repeated Ziran web builds, including child CPU and tool calls.

Run from the SDK root with source paths. Use a private SDK cache for the whole
sequence. The wrapper only counts invocations and always runs the real emcc.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import resource
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def measure(command, env, sample):
    if not sample:
        return subprocess.run(command, env=env, cwd=ROOT, capture_output=True), {}
    import psutil
    peak = threads = optimizers = 0
    with subprocess.Popen(command, env=env, cwd=ROOT, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as process:
        root = psutil.Process(process.pid)
        while True:
            try:
                stdout, stderr = process.communicate(timeout=0.05)
                break
            except subprocess.TimeoutExpired:
                pass
            rss = workers = count = 0
            try:
                children = root.children(recursive=True)
            except psutil.NoSuchProcess:
                continue
            for child in [root, *children]:
                try:
                    rss += child.memory_info().rss
                    if child.name() == 'wasm-opt':
                        workers += child.num_threads()
                        count += 1
                except psutil.NoSuchProcess:
                    pass
            peak = max(peak, rss)
            threads = max(threads, workers)
            optimizers = max(optimizers, count)
    return subprocess.CompletedProcess(command, process.returncode, stdout, stderr), dict(
        peak_summed_rss_mib=round(peak / 1048576, 1), peak_wasm_opt_threads=threads,
        peak_wasm_opt_processes=optimizers)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('sources', nargs='+', type=Path)
    parser.add_argument('--rounds', type=int, default=2)
    parser.add_argument('--memory', action='store_true',
                        help='Sample summed process tree RSS every 50 ms (requires psutil, shared pages count twice)')
    parser.add_argument('--check-fit', action='store_true',
                        help='For one cuttable runtime, verify reuse and recovery from a damaged entry')
    parser.add_argument('--alternate-fit', action='store_true',
                        help='Alternate reuse and refitting of the same linked engines in the private cache')
    args = parser.parse_args()
    if args.alternate_fit and (args.check_fit or args.rounds < 3):
        parser.error('--alternate-fit needs at least three rounds without --check-fit')
    if args.check_fit and (len(args.sources) != 1 or args.rounds < 3):
        parser.error('--check-fit needs a single source and at least three rounds')
    emcc = os.environ.get('EMCC') or shutil.which('emcc') or str(Path.home() / 'emsdk/upstream/emscripten/emcc')
    if args.rounds < 1:
        parser.error('--rounds must be positive')
    compiler = ROOT / 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='zx-web-bench-') as tmp:
        folder = Path(tmp)
        driver = folder / 'emcc'
        log = folder / 'calls'
        driver.write_text('''#!/bin/sh
case " $* " in
  *' --version '*) kind=version ;;
  *' -c '*) kind=compile ;;
  *' -r '*) kind=relocatable ;;
  *) kind=link ;;
esac
printf '%s\\n' "$kind" >> "$ZX_CALL_LOG"
exec "$ZX_REAL_EMCC" "$@"
''')
        driver.chmod(0o700)
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), XDG_CACHE_HOME=str(folder / 'cache'),
                   ZX_REAL_EMCC=emcc, ZX_CALL_LOG=str(log), EMCC=str(driver), ZIRAN_WEB_ENGINE='build')
        hashes = {}
        fitted = folder / 'cache/ziran/web-fitted'
        slots = {}
        original = None
        for iteration in range(args.rounds):
            refit = iteration > 0 and iteration % 2 == 0
            for i, src in enumerate(args.sources):
                if args.alternate_fit:
                    existing = set(fitted.glob('*'))
                    if iteration:
                        slot, digest = slots[i]
                        stat = slot.stat()
                        if refit:
                            slot.unlink()
                stem = folder / f'out-{iteration}-{i}' / 'app'
                stem.parent.mkdir()
                log.write_text('')
                before = resource.getrusage(resource.RUSAGE_CHILDREN)
                start = time.monotonic()
                command = [compiler, 'build', src.resolve(), '--target', 'web', '-o', stem]
                result, samples = measure(command, env, args.memory)
                elapsed = time.monotonic() - start
                after = resource.getrusage(resource.RUSAGE_CHILDREN)
                if result.returncode:
                    raise SystemExit(result.stderr.decode(errors='replace')[-1000:])
                cpu = after.ru_utime + after.ru_stime - before.ru_utime - before.ru_stime
                outputs = {}
                for f in sorted(stem.parent.iterdir()):
                    if f.is_file():
                        with f.open('rb') as stream:
                            outputs[f.name] = hashlib.file_digest(stream, 'sha256').hexdigest()
                if not outputs or hashes.setdefault(src, outputs) != outputs:
                    raise SystemExit(f'Changed or missing output for {src}')
                if args.alternate_fit:
                    if not iteration:
                        created = set(fitted.glob('*')) - existing
                        if len(created) != 1:
                            raise SystemExit(f'Expected a distinct fitted slot for {src}')
                        slot = created.pop()
                        slots[i] = slot, hashlib.sha256(slot.read_bytes()).digest()
                    elif hashlib.sha256(slot.read_bytes()).digest() != digest:
                        raise SystemExit(f'Changed fitted engine for {src}')
                    elif not refit and slot.stat().st_ctime_ns != stat.st_ctime_ns:
                        raise SystemExit(f'Rewrote fitted cache hit for {src}')
                    samples['fit_round'] = 'first' if not iteration else 'refit' if refit else 'repeat'
                if args.check_fit:
                    slot, = fitted.iterdir()
                    data = slot.read_bytes()
                    if iteration == 0:
                        original = data, slot.stat().st_mtime_ns
                    elif iteration == 1:
                        assert original == (data, slot.stat().st_mtime_ns), 'cache entry rewritten on hit'
                        slot.write_bytes(data[:-1])
                    elif iteration == 2:
                        assert original[0] == data, 'damaged entry was not rebuilt'
                print(json.dumps(dict(source=src.name, iteration=iteration, seconds=round(elapsed, 3),
                                      cpu_s=round(cpu, 3), **samples, calls=log.read_text().splitlines(),
                                      bytes=sum(f.stat().st_size for f in stem.parent.iterdir()),
                                      digest=hashlib.sha256(json.dumps(outputs).encode()).hexdigest())), flush=True)


if __name__ == '__main__':
    main()
