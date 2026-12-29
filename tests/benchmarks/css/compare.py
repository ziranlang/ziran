"""Alternate two builds of attributes.c or order.c and compare CPU medians."""
import statistics
import subprocess
import sys

before, after = sys.argv[1:]
samples = {before: [], after: []}
labels = None
for trial in range(5):
    for binary in ([after, before] if trial % 2 else [before, after]):
        rows = subprocess.check_output([binary], text=True).splitlines()
        fields = [row.rsplit(' ', 2) for row in rows]
        output = [label for label, _, _ in fields]
        if labels is None:
            labels = output
        if not output or output != labels:
            sys.exit(f'Output mismatch in {binary}: {output}')
        samples[binary].append([float(ms) for _, ms, _ in fields])
for i, label in enumerate(labels):
    old, new = [statistics.median(row[i] for row in samples[path])
                for path in (before, after)]
    print(f'{label} {old:.3f} -> {new:.3f} ms ({old / new:.1f}x)')
