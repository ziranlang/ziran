"""Separate Chrome animation timestamps from Jungle's WebGL submissions."""

import argparse
import csv
import json
from math import isfinite
from pathlib import Path
from statistics import mean

COLUMNS = ('event', 'start_ms', 'duration_ms', 'draws')


def extract(path):
    # The CDP capture stores requestAnimationFrame timestamps separately from
    # performance.now() around the WASM exports. Do not pair them by position.
    _, visible, _, callbacks, trace, _ = json.loads(path.read_text())['data']
    if visible != 'visible':
        raise ValueError('Expected a foreground tab')
    rows = [('raf', t, '', '') for t in callbacks]
    rows.extend((name, start, elapsed, draws)
                for name, start, elapsed, draws, *_ in trace if name == 'ui_frame')
    return sorted(rows, key=lambda row: row[1])


def read_csv(path):
    with path.open(newline='') as source:
        reader = csv.reader(source)
        if tuple(next(reader)) != COLUMNS:
            raise ValueError('Unexpected capture columns')
        return list(reader)


def report(rows):
    callbacks, frames = [], []
    for event, start, elapsed, draws in rows:
        t = float(start)
        if not isfinite(t) or t < 0:
            raise ValueError('Invalid timestamp')
        if event == 'raf':
            callbacks.append(t)
        elif event == 'ui_frame':
            if int(draws) > 2:
                duration = float(elapsed)
                if not isfinite(duration) or duration < 0:
                    raise ValueError('Invalid call duration')
                frames.append((t, duration))
        else:
            raise ValueError(f'Unknown event {event}')
    if len(callbacks) < 61 or len(frames) < 2:
        raise ValueError('Need 61 animation callbacks and two scene submissions')
    if any(b <= a for a, b in zip(callbacks, callbacks[1:])):
        raise ValueError('Animation timestamps must increase')
    best = min(b - a for a, b in zip(callbacks, callbacks[60:]))
    print(f'Fastest 60 callback intervals: {60000 / best:.3f} Hz')
    active = [t for t in callbacks if frames[0][0] <= t <= frames[-1][0]]
    if len(active) >= 61:
        best = min(b - a for a, b in zip(active, active[60:]))
        print(f'Fastest 60 callback intervals during scene window: {60000 / best:.3f} Hz')
    print('Window     scenes   scenes/s   mean call ms   mean gap ms   calls <= 1000/58 ms')
    first = frames[0][0]
    for label, group in [('full', frames)] + [
        (f'{s}-{s + 10}s', [f for f in frames if s * 1000 <= f[0] - first < (s + 10) * 1000])
        for s in range(0, 1 + int((frames[-1][0] - first) / 1000), 10)
    ]:
        if len(group) < 2:
            continue
        # The last call has no following interval in this window. Count it as
        # a submission but exclude it from both parts of the time breakdown.
        span = group[-1][0] - group[0][0]
        calls = [duration for _, duration in group[:-1]]
        gaps = [b - a - duration for (a, duration), (b, _) in zip(group, group[1:])]
        if span <= 0 or min(gaps) < -1.1:  # starts rounded to ms, durations to 0.1 ms
            raise ValueError('Invalid or overlapping scene submissions')
        rate = 1000 * len(calls) / span
        within = sum(duration <= 1000 / 58 for _, duration in group)
        print(f'{label:10} {len(group):6} {rate:10.2f} {mean(calls):14.2f} '
              f'{mean(gaps):13.2f} {within:9}/{len(group)}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('capture', type=Path, nargs='?',
                        default=Path(__file__).with_name('moto-portrait.csv'))
    parser.add_argument('--export', type=Path, help='Save timing columns only')
    args = parser.parse_args()
    rows = extract(args.capture) if args.capture.suffix == '.json' else read_csv(args.capture)
    report(rows)
    if args.export:
        with args.export.open('x', newline='') as destination:
            writer = csv.writer(destination, lineterminator='\n')
            writer.writerow(COLUMNS)
            writer.writerows(rows)


if __name__ == '__main__':
    main()
