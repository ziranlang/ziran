"""Measure incremental AcroForm extraction cost against the pre-widget reader."""
from pathlib import Path
from statistics import median
import subprocess
import tempfile
from benchmark_links import build
from run import HERE, document
from test_widgets import dense


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        baseline, current = Path(tmp)/'baseline', Path(tmp)/'current'
        timer = HERE/'benchmark_widgets.c'
        build(baseline, '947aca88987e90fbe3da15369d22900c8ed6fbd7', timer)
        build(current, timer=timer)
        for count in (1, 128, 512, 1024):
            data = dense(document, count)
            samples = {baseline: [], current: []}
            for batch in range(6):
                for binary in list(samples)[::(-1 if batch%2 else 1)]:
                    result = subprocess.check_output([binary, str(count)], input=data, timeout=30)
                    reads = list(map(float, result.splitlines()))
                    assert len(reads) == 9
                    samples[binary].append(median(reads))
            for binary, runs in samples.items():
                print(count, binary.name, runs, 'median ms', round(median(runs), 6))
