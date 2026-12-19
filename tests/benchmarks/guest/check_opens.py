"""Check the recorded adaptive guest presentation evidence without a device.

Reads the tracked observations in tests/benchmarks/guest/adaptive-guest-opens.csv for both
series (portable builds 13 and 18 against adaptive builds 14 and 17), verifies
the schema, counts, timing relationships and percentiles, and flags adaptive
regressions above the 5% investigation threshold. Exits nonzero on violation.
"""
import argparse
import csv
import math
import statistics
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
DEFAULT_CSV = ROOT / 'tests/benchmarks/guest/adaptive-guest-opens.csv'

HEADER = [
    'build', 'mode', 'pair', 'opening', 'battery_C', 'host_TotalTime_ms',
    'post_pair_PSS_KiB', 'at_input_portable', 'portable', 'compiled', 'attempts',
    'open_up_us', 'open_draw_us', 'open_submit_us', 'open_present_us',
    'open_intervals_us', 'input_up_us', 'input_draw_us', 'input_submit_us',
    'input_present_us', 'close_up_us', 'close_draw_us', 'close_submit_us',
    'close_present_us',
]
EVENTS = ('open', 'input', 'close')
SERIES = (('13', '14'), ('18', '17'))  # portable, adaptive; recorded in adaptive-guest.md
SESSION_ENTRIES = {'cold': (15, 18), 'warm': (12, 15)}  # at first input, session total
DRAW_SKEW_US = 4000       # draw start is no more than 4 ms before touch up returned
ACTION_LIMIT_US = 500000  # presentations and open intervals stay within 500 ms
REGRESSION_LIMIT = 0.05

PROBLEMS = []


def problem(message):
    PROBLEMS.append(message)


def nearest_rank(values, fraction):
    ordered = sorted(values)
    return ordered[math.ceil(fraction * len(ordered)) - 1]


def load_observations(path):
    with path.open(newline='') as stream:
        reader = csv.reader(stream)
        header = next(reader)
        if header != HEADER:
            problem('csv header mismatch: %r' % (header,))
            return []
        rows = []
        for number, record in enumerate(reader, start=2):
            if len(record) != len(HEADER):
                problem('csv line %d has %d fields' % (number, len(record)))
                continue
            rows.append(dict(zip(HEADER, record)))
        return rows


def check_structure(rows):
    if len(rows) != 240:
        problem('expected 240 observations, found %d' % len(rows))
    seen = set()
    for row in rows:
        key = tuple(row[column] for column in HEADER)
        if key in seen:
            problem('duplicate observation: build %s pair %s %s' %
                    (row['build'], row['pair'], row['opening']))
        seen.add(key)
    for portable, adaptive in SERIES:
        for build, mode in ((portable, 'portable'), (adaptive, 'adaptive')):
            group = [row for row in rows if row['build'] == build]
            if {row['mode'] for row in group} != {mode}:
                problem('build %s must run in %s mode' % (build, mode))
            check_build(build, group)


def check_build(build, rows):
    by_pair = {}
    for row in rows:
        by_pair.setdefault(int(row['pair']), []).append(row)
    for opening in ('cold', 'warm'):
        group = [row for row in rows if row['opening'] == opening]
        if sorted(int(row['pair']) for row in group) != list(range(1, 31)):
            problem('build %s lacks one %s observation per pair 1..30' % (build, opening))
    for pair, group in sorted(by_pair.items()):
        if len(group) != 2 or {row['opening'] for row in group} != {'cold', 'warm'}:
            problem('build %s pair %d lacks exactly one cold and one warm row' % (build, pair))
            continue
        if group[0]['opening'] != 'cold':
            problem('build %s pair %d records the warm session before the cold one' % (build, pair))
        fields = ('battery_C', 'host_TotalTime_ms', 'post_pair_PSS_KiB')
        if len({tuple(row[name] for name in fields) for row in group}) != 1:
            problem('build %s pair %d disagrees on per-pair %s' % (build, pair, '/'.join(fields)))
        for row in group:
            at_input, total = SESSION_ENTRIES[row['opening']]
            entries = (int(row['at_input_portable']), int(row['portable']))
            where = 'build %s pair %d %s' % (build, pair, row['opening'])
            if entries != (at_input, total):
                problem('%s guest entries %s, expected %d at first input and %d total' %
                        (where, entries, at_input, total))
            if int(row['compiled']) or int(row['attempts']):
                problem('%s compiled=%s attempts=%s, expected zero' %
                        (where, row['compiled'], row['attempts']))
            if not 0 < int(row['at_input_portable']) <= int(row['portable']):
                problem('%s did not run its first input portably' % where)


def check_timing(rows):
    for row in rows:
        for event in EVENTS:
            up = int(row[event + '_up_us'])
            draw = int(row[event + '_draw_us'])
            submit = int(row[event + '_submit_us'])
            present = int(row[event + '_present_us'])
            label = 'build %s pair %s %s %s' % (row['build'], row['pair'], row['opening'], event)
            if draw < up - DRAW_SKEW_US:
                problem('%s draw starts more than 4 ms before touch up' % label)
            if not 0 < up <= submit < present <= ACTION_LIMIT_US:
                problem('%s must order touch up, submission and presentation' % label)
        values = [int(value) for value in row['open_intervals_us'].split()]
        expected = 2 if row['opening'] == 'cold' else 1
        if len(values) != expected or any(not 0 < value <= ACTION_LIMIT_US for value in values):
            problem('build %s pair %s %s must list %d open intervals within 500 ms' %
                    (row['build'], row['pair'], row['opening'], expected))


def action_statistics(rows, build):
    """Return median and nearest-rank p95 in milliseconds per cold/warm action."""
    group = [row for row in rows if row['build'] == build]
    stats = {}
    for opening in ('cold', 'warm'):
        selected = [row for row in group if row['opening'] == opening]
        for event in EVENTS:
            present = [int(row[event + '_present_us']) / 1000 for row in selected]
            stats['%s %s' % (opening, event)] = (statistics.median(present),
                                                 nearest_rank(present, 0.95))
    return stats


def report_statistics(rows):
    flags = []
    for index, (portable, adaptive) in enumerate(SERIES, start=1):
        base = action_statistics(rows, portable)
        optimized = action_statistics(rows, adaptive)
        print('series %d, build %s portable vs build %s adaptive, median/p95 ms:' %
              (index, portable, adaptive))
        for label in base:
            before = base[label]
            after = optimized[label]
            print('  %-13s %8.3f %8.3f   %8.3f %8.3f' % ((label,) + before + after))
            for name, was, now in zip(('median', 'p95'), before, after):
                change = (now - was) / was
                if change > REGRESSION_LIMIT:
                    flags.append('series %d %s %s: %.3f -> %.3f ms (+%.2f%%)' %
                                 (index, label, name, was, now, change * 100))
    return flags


def main():
    parser = argparse.ArgumentParser(description='Check recorded adaptive guest opens evidence.')
    parser.add_argument('--csv', type=Path, default=DEFAULT_CSV,
                        help='observation CSV to check (default: tracked evidence)')
    args = parser.parse_args()
    rows = load_observations(args.csv)
    print('%s: %d observations' % (args.csv, len(rows)))
    if rows:
        check_structure(rows)
        check_timing(rows)
    if PROBLEMS:
        print('%d evidence problem(s):' % len(PROBLEMS))
        for entry in PROBLEMS[:10]:
            print('  FAIL ' + entry)
        return 1
    flags = report_statistics(rows)
    print('schema, counts and timing checks passed; regressions above %.0f%%: %d' %
          (REGRESSION_LIMIT * 100, len(flags)))
    for flag in flags:
        print('  FLAG ' + flag)
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
