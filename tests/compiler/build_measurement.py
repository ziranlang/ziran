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
        assert records[-1]['largest_child_rss_kib'] >= 16 * 1024
        assert records[-1]['user_seconds'] > 0 and records[-1]['system_seconds'] >= 0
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
        cache = Path(directory) / 'cache'
        cache.mkdir()
        artifact = cache / 'unit.o'
        artifact.write_bytes(b'existing output')
        command = [sys.executable, str(ROOT / 'tests/benchmarks/platform-runners/build-speed.py'),
                   '--label', 'fresh-output-test', '--output', str(journal), '--artifact', str(artifact),
                   '--cache', str(cache), '--cache', str(Path(directory) / 'absent-cache'), '--',
                   sys.executable, '-c', 'pass']
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 1, 'a successful command leaving an old artifact must be rejected'
        finish = json.loads(journal.read_text().splitlines()[-1])
        assert not finish['artifacts'][0]['fresh'] and not finish['measurement_valid']
        start = next(row for row in reversed([json.loads(line) for line in journal.read_text().splitlines()])
                     if row['event'] == 'start')
        assert start['caches_before'] == finish['caches_after']
        assert start['caches_before'][0]['files'] == 1
        assert start['caches_before'][0]['bytes'] == len(b'existing output')
        assert not start['caches_before'][1]['exists']
        command[-1] = ('import pathlib; p=pathlib.Path(' + repr(str(artifact)) + '); '
                       'p.write_bytes(b"fresh output"); p.with_suffix(".lock").touch()')
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        finish = json.loads(journal.read_text().splitlines()[-1])
        assert finish['artifacts'][0]['fresh'] and finish['measurement_valid']
        after = finish['caches_after'][0]
        assert after['files'] == 2 and after['files_by_suffix'] == {'.lock': 1, '.o': 1}
        assert after['bytes'] == len(b'fresh output')
        assert after['allocated_bytes'] >= after['bytes']
        assert after['names_sha256'] != start['caches_before'][0]['names_sha256']
        assert not finish['caches_after'][1]['exists']
        # A tracked journal is an intentional write by the collector itself.
        # Exclude only that file, while still rejecting actual source edits.
        repository = Path(directory) / 'repository'
        repository.mkdir()
        tracked = repository / 'source.txt'
        tracked.write_text('original')
        tracked_journal = repository / 'measurements.jsonl'
        tracked_journal.write_text('')
        subprocess.run(['git', 'init', '-q', '--initial-branch=master', str(repository)], check=True)
        subprocess.run(['git', '-C', str(repository), 'add', '.'], check=True)
        subprocess.run(['git', '-C', str(repository), '-c', 'user.name=Waozi',
                        '-c', 'user.email=waozi@proton.me', 'commit', '-qm', 'Fixture'], check=True)
        command = [sys.executable, str(ROOT / 'tests/benchmarks/platform-runners/build-speed.py'),
                   '--label', 'tracked-journal-test', '--output', str(tracked_journal),
                   '--source', str(repository), '--', sys.executable, '-c', 'pass']
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 0, 'collector journal writes must not invalidate stable sources'
        finish = json.loads(tracked_journal.read_text().splitlines()[-1])
        assert finish['sources_stable'] and finish['measurement_valid']
        assert finish['sources_after'][0]['excluded_journal'] == 'measurements.jsonl'
        command[-1] = 'import pathlib; pathlib.Path(' + repr(str(tracked)) + ').write_text("changed")'
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 1, 'real tracked source drift must still be rejected'
        finish = json.loads(tracked_journal.read_text().splitlines()[-1])
        assert not finish['sources_stable'] and not finish['measurement_valid']
    print('PASS build measurement: streamed output, real allocation, elapsed time, child status, '
          'source-drift and stale-output rejection, real cache snapshots')


if __name__ == '__main__':
    main()
