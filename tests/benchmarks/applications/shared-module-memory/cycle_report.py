"""Check the complete editor rotation schedule and summarize post-warmup resources."""
import json
from pathlib import Path
from statistics import median
import sys


def report(path):
    with path.open() as stream:
        header, *rows, footer = map(json.loads, stream)
    if footer != {'closed': True} or len(rows) != header['cycles']:
        raise ValueError('incomplete run')
    if len(rows) < 100 or len(rows) % 4:
        raise ValueError('expected at least 100 cycles in complete four-cycle blocks')
    if header['images']['A'][:2] == header['images']['B'][:2]:
        raise ValueError('independent images required')
    renderer = header['hashes']['ziran-ui']
    live = renderer
    groups = {}
    for i, row in enumerate(rows, 1):
        kind = 'AB'[(i-1) % 2]
        rotate = (i-1) % 4 < 2
        if (row['cycle'], row['editor'], row['replaced']) != (i, kind, rotate):
            raise ValueError(f'incorrect close order at {i}')
        if row['changes'].keys() - {'ziran-ui', 'ziran-compile'}:
            raise ValueError(f'application changed at {i}')
        renderer = row['changes'].get('ziran-ui', renderer)
        if kind == 'A' and rotate:
            live = renderer
        for editor in 'AB':
            values = row['resources'][editor]
            if len(values) != 4 or any(type(x) is not int or x <= 0 for x in values):
                raise ValueError(f'invalid sample at {i}')
            # Balance both close orders and both launch paths in each window.
            if i > 20:
                build = live if editor == 'A' else header['hashes']['werk']
                first = 1 + (i-1)//20 * 20
                key = (editor, build, first)
                groups.setdefault(key, []).append(values)
    print(len(rows), 'cycles, both final closes verified')
    for (editor, build, window), samples in sorted(groups.items()):
        print(editor, build[:12], 'cycles', window, 'to', min(len(rows), window+19), len(samples), 'samples')
        for field, values in zip(('fds', 'threads', 'maps', 'private KiB'), zip(*samples)):
            print(field, 'min/median/max', min(values), median(values), max(values))


if __name__ == '__main__':
    report(Path(sys.argv[1]))
