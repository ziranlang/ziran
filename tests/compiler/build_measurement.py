#!/usr/bin/env python3
"""Check the build journal against real output, child allocation and failure."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    with tempfile.TemporaryDirectory() as directory:
        journal = Path(directory) / 'measurements.jsonl'
        source = Path(directory) / 'input.txt'
        source.write_text('before')
        command = [sys.executable, str(ROOT / 'tests/benchmarks/platform-runners/build-speed.py'),
                   '--label', 'collector-test', '--output', str(journal), '--input', str(source), '--',
                   sys.executable, '-c',
                   'import time,sys,pathlib; data=bytearray(16*1024*1024); print("child-output", flush=True); '
                   'pathlib.Path(sys.argv[1]).write_text("after"); time.sleep(0.7); raise SystemExit(7)', str(source)]
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 7, result.stderr
        records = [json.loads(line) for line in journal.read_text().splitlines()]
        assert records[0]['event'] == 'start'
        assert records[-1]['event'] == 'finish'
        assert records[-1]['exit_code'] == 7
        assert records[-1]['wall_seconds'] >= 0.7
        assert records[-1]['aggregate_rss_peak_bytes'] >= 16 * 1024**2
        assert not records[-1]['inputs_stable'] and not records[-1]['measurement_valid']
        assert records[0]['inputs'][0]['sha256'] != records[-1]['inputs_after'][0]['sha256']
        assert 'child-output' in ''.join(row['text'] for row in records if row['event'] == 'output')
        assert [row['elapsed_seconds'] for row in records] == sorted(row['elapsed_seconds'] for row in records)
        command[-2] = command[-2].replace('SystemExit(7)', 'SystemExit(0)')
        source.write_text('before')
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 1, 'a successful build with changed inputs must be rejected'
        finish = json.loads(journal.read_text().splitlines()[-1])
        assert finish['exit_code'] == 0 and not finish['measurement_valid']
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        finish = json.loads(journal.read_text().splitlines()[-1])
        assert finish['inputs_stable'] and finish['measurement_valid']
        artifact = Path(directory) / 'output.bin'
        artifact.write_bytes(b'existing output')
        command = [sys.executable, str(ROOT / 'tests/benchmarks/platform-runners/build-speed.py'),
                   '--label', 'fresh-output-test', '--output', str(journal), '--artifact', str(artifact), '--',
                   sys.executable, '-c', 'pass']
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 1, 'a successful command leaving an old artifact must be rejected'
        finish = json.loads(journal.read_text().splitlines()[-1])
        assert not finish['artifacts'][0]['fresh'] and not finish['measurement_valid']
        command[-1] = 'import pathlib; pathlib.Path(' + repr(str(artifact)) + ').write_bytes(b"fresh output")'
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        finish = json.loads(journal.read_text().splitlines()[-1])
        assert finish['artifacts'][0]['fresh'] and finish['measurement_valid']
    print('PASS build measurement: streamed output, real allocation, elapsed time, child status, source-drift and stale-output rejection')


if __name__ == '__main__':
    main()
