#!/usr/bin/env python3
"""Measure SDK preparation and publication with no build tools on PATH."""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--rounds', type=int, default=20)
    rounds = parser.parse_args().rounds
    if rounds < 1:
        parser.error('rounds must be positive')
    with tempfile.TemporaryDirectory(prefix='publish-runs-') as tmp:
        work = Path(tmp)
        source = work / 'entry.lua'
        source.write_text('print(42)\n')
        env = dict(os.environ, ZIRAN_ROOT=str(ROOT), ZIRAN_WEB_ENGINE='build', BUILD_DIR=tmp)
        env.setdefault('EMCC_CORES', '2')
        env.setdefault('BINARYEN_CORES', '2')

        def run(name, prepare=False):
            output = work / name / 'custom-name'
            options = dict(env, XDG_CACHE_HOME=str(work / ('cache-' + name)),
                           ZIRAN_WEB_PREVIEW='prepare' if prepare else '1')
            if not prepare:
                options.update(PATH=str(work / 'empty'), HOME=str(work / 'empty'))
            start = time.perf_counter()
            subprocess.run([ROOT / 'build/ziran-compile', 'build', source, '--target', 'web',
                            '-o', output], env=options, cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
            elapsed = round((time.perf_counter() - start) * 1000, 2)
            return elapsed

        print(json.dumps(dict(prepare_ms=run('prep', True),
                              pack_bytes=(work / 'ziran-preview.pack').stat().st_size)), flush=True)
        original = None
        for case in ('fresh_cache', 'repeat', 'edit'):
            times = []
            for i in range(rounds):
                if case == 'edit':
                    source.write_text(f'print({50 + i})\n')
                folder = str(i) if case == 'fresh_cache' else '0'
                times.append(run(folder))
                outputs = {}
                for file in sorted((work / folder).glob('custom-name*')):
                    with file.open('rb') as stream:
                        outputs[file.name] = hashlib.file_digest(stream, 'sha256').hexdigest()
                image = outputs.pop('custom-name-web.zx')
                assert 'custom-name.wasm' in outputs and 'custom-name.js' in outputs
                if original is None:
                    original = outputs
                    previous = image
                assert original == outputs and (previous != image) == (case == 'edit')
                previous = image
            print(json.dumps(dict(case=case, ms=times, median_ms=statistics.median(times),
                                  p95_ms=sorted(times)[math.ceil(0.95 * rounds) - 1])), flush=True)


if __name__ == '__main__':
    main()
