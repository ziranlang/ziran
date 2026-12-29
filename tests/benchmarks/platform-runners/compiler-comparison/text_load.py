"""Compare indexed ZX readers linked against successive runtime builds."""
from itertools import permutations
import json
from pathlib import Path
from statistics import median
import subprocess
import sys
import os

from compare import digest, READER


def main(guest, output, *executables):
    assert len(executables) == 3
    subprocess.run([READER, guest], check=True, stdout=subprocess.DEVNULL)
    tools = dict(zip(('before', 'validator', 'combined'), executables))
    fingerprints = {k: digest(v) for k, v in tools.items()}
    data = dict(guest=digest(guest), cpu=sorted(os.sched_getaffinity(0)),
                executables=fingerprints, rounds=[])
    for order in permutations(tools):
        row = {}
        for key in order:
            result = json.loads(subprocess.check_output([tools[key], guest]))
            assert data.setdefault('texts', result['texts']) == result['texts']
            row[key] = result['samples_ms']
        data['rounds'].append(row)
    assert fingerprints == {k: digest(v) for k, v in tools.items()}
    assert data['guest'] == digest(guest)
    for key in tools:
        print(key, median(x for row in data['rounds'] for x in row[key]),
              [round(median(row[key]), 3) for row in data['rounds']])
    with output.open('x') as stream:
        json.dump(data, stream, indent=2)
        stream.write('\n')


if __name__ == '__main__':
    main(*map(Path, sys.argv[1:]))
