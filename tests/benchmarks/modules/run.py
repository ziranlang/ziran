#!/usr/bin/env python3
"""Compare identical edits in isolated ZX runners, excluding builds and warm-up."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import math
import os
import platform
from pathlib import Path
import statistics
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


def measure(key, directory):
    image = directory / (key + '.zx')
    subprocess.run([ROOT / 'ziran', 'build', HERE / (key + '.c'), '--target', 'zx',
                    '-o', image], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    # wait4 reports the runner's peak RSS on Linux, independent of the compiler
    # and previous samples. The output stream never occupies a pipe buffer.
    with tempfile.TemporaryFile() as output:
        with subprocess.Popen([ROOT / 'build/ziran-compile', 'run', image],
                              cwd=ROOT, stdout=output) as child:
            _, status, usage = os.wait4(child.pid, 0)
            child.returncode = os.waitstatus_to_exitcode(status)
            if child.returncode:
                raise SystemExit(f'{key} exited with {child.returncode}')
        output.seek(0)
        samples = [json.loads(line) for line in output]
    if len(samples) != 20:
        raise SystemExit(f'{key} returned {len(samples)} edits, expected 20')
    durations = [row['ms'] for row in samples]
    times = sorted(durations)
    if times[0] < 0 or sum(times) <= 0:
        raise SystemExit(f'{key} timer precision insufficient or clock moved backwards')
    signatures = [hashlib.sha256(json.dumps(row['output'], sort_keys=True).encode()).hexdigest()
                  for row in samples]
    if len(set(signatures)) != 2 or signatures[2:] != signatures[:-2]:
        raise SystemExit(f'{key} did not alternate between two distinct outputs')
    return signatures, dict(image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(),
                            edits=len(samples), median_ms=statistics.median(times),
                            p95_ms=times[math.ceil(.95 * len(times)) - 1],
                            edits_per_second=round(1000 * len(times) / sum(times), 2),
                            peak_rss_kib=usage.ru_maxrss,
                            min_reused=min(row['reused'] for row in samples),
                            total=max(row['total'] for row in samples), samples_ms=durations)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', choices=['xterm', 'marked'])
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    result = dict(measured=datetime.now(timezone.utc).isoformat(timespec='seconds'),
                  platform=f'{platform.system()} {platform.machine()}',
                  runtime='ZX interpreter', warmup=3,
                  revisions={project: subprocess.check_output(
                      ['git', 'rev-parse', 'HEAD'], cwd=ROOT / path, text=True).strip()
                      for project, path in [('ziran', '.'), ('terminal', 'modules/terminal'),
                                            ('text', 'modules/text')]})
    with tempfile.TemporaryDirectory(prefix='ziran-edits-') as tmp:
        for name in [args.module] if args.module else ['xterm', 'marked']:
            full, baseline = measure(name + '-full', Path(tmp))
            edits, incremental = measure(name + '-incremental', Path(tmp))
            if edits != full or not incremental['min_reused'] or baseline['min_reused']:
                raise SystemExit(f'{name} output mismatch or unexpected reuse')
            if name == 'marked':
                baseline['total'] = incremental['total']
            result[name] = dict(full=baseline, incremental=incremental)
    report = json.dumps(result, indent=2) + '\n'
    if args.output:
        args.output.write_text(report)
    print(report, end='')


if __name__ == '__main__':
    main()
