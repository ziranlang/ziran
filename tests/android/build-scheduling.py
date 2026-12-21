#!/usr/bin/env python3
"""Exercise the production ABI dispatcher: overlap, budget and failure joining."""
import hashlib
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def main():
    source = (ROOT / 'android/build.sh').read_text()
    setup = source[source.index('ABIS=${'):source.index('# Build the shared host tool')]
    dispatch = source[source.index('abi_pids=\n'):source.index('rm -f "$SYMBOLS"')]
    home = Path(os.environ.get('XDG_CACHE_HOME', ''))
    if not home.is_absolute():
        home = Path.home() / '.cache'
    scratch = home / 'ziran/projects' / hashlib.sha256(os.fsencode(ROOT)).hexdigest() / 'tests'
    scratch.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=scratch) as temporary:
        events = Path(temporary) / 'events'
        # Child work records both boundaries; the dispatcher must join every
        # failure before returning and keep different ABI state isolated.
        worker = '''build_abi() (
    printf 'start %s %s\n' "$1" "$2" >> "$EVENTS"
    sleep 0.05
    printf 'end %s\n' "$1" >> "$EVENTS"
    [ "$1" != "$FAIL_ABI" ]
)
'''
        for jobs, abis, failed in [
                (1, 'armeabi-v7a arm64-v8a', ''),
                (4, 'armeabi-v7a arm64-v8a x86 x86_64', ''),
                (8, 'armeabi-v7a arm64-v8a', ''),
                (5, 'armeabi-v7a arm64-v8a', ''),
                (4, 'armeabi-v7a arm64-v8a', 'armeabi-v7a'),
                (4, 'arm64-v8a arm64-v8a', ''),
                (4, 'bad-abi', '')]:
            events.write_text('')
            env = dict(os.environ, ZIRAN_ANDROID_ABIS=abis, EVENTS=str(events), FAIL_ABI=failed)
            command = 'set -eu\nJOBS=' + str(jobs) + '\n' + setup + worker + dispatch
            result = subprocess.run(['sh', '-c', command], env=env, capture_output=True, text=True)
            invalid = len(set(abis.split())) != len(abis.split()) or abis == 'bad-abi'
            assert (result.returncode != 0) == bool(failed or invalid), result.stderr
            active, peak, units = {}, 0, 0
            for line in events.read_text().splitlines():
                event, abi, *budget = line.split()
                if event == 'start':
                    assert abi not in active
                    units = int(budget[0])
                    active[abi] = units
                    peak = max(peak, len(active))
                    assert sum(active.values()) <= jobs
                else:
                    del active[abi]
            assert not active, 'dispatcher returned with an ABI still running'
            if not invalid:
                assert peak == min(jobs, len(abis.split())), events.read_text()
                assert units == jobs // min(jobs, len(abis.split()))
    print('PASS ABI scheduler: bounded overlap, serial budget, isolated state, validation and failure joining')


if __name__ == '__main__':
    main()
