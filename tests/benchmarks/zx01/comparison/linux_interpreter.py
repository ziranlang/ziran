"""Time ZX01 workloads on Linux, checking each launch against native C.

Run with --build for fresh images. Pass two runner paths for alternating trials.
"""
import argparse
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[4]
CASES = {'integer': (1, 2000000), 'float': (2, 2000000), 'control': (3, 1000000),
         'calls': (4, 3000), 'collections': (6, 500000), 'allocation': (8, 1000)}


def workload(name):
    if name == 'reduction_edges':
        return Path(__file__).with_name('reduction_edges.c').read_text()
    case, rounds = CASES[name]
    source = Path(__file__).with_name('workload.c').read_text()
    for macro, value in [('BENCH_CASE 0', case), ('BENCH_ROUNDS 20000', rounds)]:
        if source.count('#define ' + macro + '\n') != 1:
            raise ValueError(f'Expected one definition of {macro}')
        source = source.replace('#define ' + macro, f'#define {macro.split()[0]} {value}')
    return source


def run(name, args):
    image = ROOT / 'build' / f'linux-loop-{name}.zx'
    with tempfile.TemporaryDirectory() as tmp:
        program = Path(tmp) / f'{name}.c'
        program.write_text(workload(name))
        native = Path(tmp) / 'reference'
        subprocess.run(['cc', '-O2', '-ffp-contract=off', program, '-o', native], check=True)
        expected = subprocess.check_output([native])
        if args.build:
            subprocess.run([ROOT / 'ziran', 'build', program, '-o', image], check=True)
    samples = {host: [] for host in args.hosts}
    for turn in range(args.runs):
        for host in reversed(args.hosts) if turn % 2 else args.hosts:
            start = time.perf_counter_ns()
            actual = subprocess.check_output([host, image], timeout=30)
            samples[host].append((time.perf_counter_ns() - start) / 1e6)
            if actual != expected:
                raise ValueError((name, host, expected, actual))
    print(name, 'verified', [round(statistics.median(s), 3) for s in samples.values()], flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', action='store_true')
    parser.add_argument('--runs', type=int, default=7)
    parser.add_argument('hosts', nargs='+')
    options = parser.parse_args()
    if options.runs < 1:
        parser.error('--runs must be positive')
    print('Median milliseconds including launch', *options.hosts, flush=True)
    for workload_name in ('reduction_edges', *CASES):
        run(workload_name, options)
