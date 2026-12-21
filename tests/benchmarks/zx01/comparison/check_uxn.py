"""Untimed actual Uxn/native/Python differential checks; never builds the SDK."""
import argparse
from datetime import datetime, timezone
import importlib.util
import hashlib
import json
from pathlib import Path
import platform
import shutil

import run


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('Preserve existing verification report')
    spec = importlib.util.spec_from_file_location('official_uxn', run.HERE.parent / 'uxn/run.py')
    official = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(official)
    provenance = official.tools(False)
    cc = shutil.which('cc')
    if not cc:
        parser.error('Native C reference compiler unavailable')
    frozen = {str(p): run.sha(p) for p in run.HERE.iterdir() if p.is_file()}
    for name in ('zx01-uxnasm', 'zx01-uxncli', 'zx01-uxn-tools.json'):
        frozen[str(run.BUILD / name)] = run.sha(run.BUILD / name)
    frozen[cc] = run.sha(cc)
    report = dict(schema=1, status='incomplete', measured_at=datetime.now(timezone.utc).isoformat(),
                  scope='Untimed correctness only; no SDK invocation or performance samples',
                  device=dict(host=platform.node(), platform=platform.platform()),
                  uxn_provenance=provenance, frozen_sha256=frozen,
                  cc_version=run.run([cc, '--version']).decode().splitlines()[0], checks=[])
    stem = run.BUILD / 'zx01-comparison-uxn-check'
    source_c, native = stem.with_suffix('.c'), stem.with_suffix('.native')
    source_tal, rom = stem.with_suffix('.tal'), stem.with_suffix('.rom')
    try:
        for case in ('integer', 'control', 'calls', 'strings', 'collections', 'io'):
            kind = run.CASES.index(case)
            inputs = [(n, b'') for n in (0, 1, 2, 3, 7, 31, 255, 256, 257, 513, run.ROUNDS)]
            if case == 'io':
                # EOF is not an input byte; include NUL, high bytes and newlines.
                inputs = [(n, data) for n in (0, run.ROUNDS) for data in
                          (b'', b'\x00', b'\xff', b'line1\nline2\n', bytes(range(256)), run.INPUT)]
            for n, data in inputs:
                expected = run.oracle(kind, n, data)
                source_c.write_text((run.HERE / 'workload.c').read_text().replace(
                    '#define BENCH_CASE 0', f'#define BENCH_CASE {kind}').replace(
                    '#define BENCH_ROUNDS 20000', f'#define BENCH_ROUNDS {n}'))
                source_tal.write_text(run.uxn_source(case, n))
                builds = [[cc, '-std=c99', '-O2', '-g0', source_c, '-o', native],
                          [run.BUILD / 'zx01-uxnasm', source_tal, rom]]
                for command in builds:
                    run.run(command, cwd=run.HERE)
                row = dict(case=case, rounds=n, input_bytes=len(data),
                           input_sha256=hashlib.sha256(data).hexdigest(),
                           expected_stdout=expected.decode(),
                           source_sha256={str(p): run.sha(p) for p in (source_c, source_tal)},
                           builds=[dict(command=list(map(str, c)), cwd=str(run.HERE)) for c in builds],
                           artifacts={str(p): run.footprint(p) for p in (native, rom)}, results={})
                report['checks'].append(row)
                for host, command in [('c', [native]), ('uxn', [run.BUILD / 'zx01-uxncli', rom])]:
                    result = run.completed(command, data)
                    row['results'][host] = dict(command=list(map(str, command)),
                        exit_code=result.returncode, stdout=result.stdout.decode(errors='replace'),
                        stderr=result.stderr.decode(errors='replace'))
                    if result.returncode or result.stdout != expected or result.stderr:
                        raise ValueError(f'{case}/{n}/{len(data)} bytes/{host}: output or exit differs')
                print(f'{case} rounds={n} stdin={len(data)}: native and Uxn match {expected!r}', flush=True)
        for path, digest in frozen.items():
            if run.sha(path) != digest:
                raise ValueError('Input/tool changed: ' + path)
        report['status'] = 'verified'
    except Exception as error:
        run.abort_capture(report, args.output, error, phase='Uxntal differential verification')
    with args.output.open('x') as stream:
        json.dump(report, stream, indent=2)
        stream.write('\n')
    print(f"Verified {len(report['checks'])} native/Uxn/Python triples; no timing samples")


if __name__ == '__main__':
    main()
