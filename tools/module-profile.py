#!/usr/bin/env python3
"""Rank ZX or native module costs and inspect one slow event across workers.

Run ZIRAN_MODULE_PROFILE=/var/tmp/app.tsv ./ziran run examples/greetings/main.ts
then python3 tools/module-profile.py /var/tmp/app.tsv --by operation.
Use --trace N to reconstruct a request on a common monotonic clock.
Times are microseconds. Percentiles use inclusive durations. CPU, elapsed,
allocation and copy totals use self costs. Concurrent processes can overlap.
"""
import argparse
from collections import defaultdict
import csv
import statistics


def rows(path, trace):
    with open(path, encoding='utf-8') as stream:
        reader = csv.DictReader(stream, delimiter='\t', quoting=csv.QUOTE_NONE)
        for row in reader:
            if row['trace'].startswith('#'):
                print(row['trace'])
                continue
            if trace is not None and int(row['trace']) != trace:
                continue
            for key in ('start_ns', 'wall_ns', 'cpu_ns', 'self_ns', 'self_cpu_ns',
                        'allocations', 'bytes', 'copied'):
                row[key] = int(row[key]) if row[key] != '-' else None
            yield row


def timeline(events):
    first = min(r['start_ns'] for r in events)
    print('    start µs     wall µs     self µs      CPU µs  pid/tid  tier  module  operation')
    for row in sorted(events, key=lambda r: r['start_ns']):
        print(f"{(row['start_ns']-first)/1000:12.2f} {row['wall_ns']/1000:11.2f} "
              f"{row['self_ns']/1000:11.2f} {row['self_cpu_ns']/1000:11.2f}  "
              f"{row['pid']}/{row['tid']}  {row['tier']}  {row['module']}  {row['operation']}")


def total(group, field):
    return sum(row[field] for row in group)


def rank(events, args):
    groups = defaultdict(list)
    for event in events:
        label = event['module']
        if args.by == 'operation' or event['tier'] == 'endpoint':
            label += '/' + event['operation']
        groups[(label, event['tier'])].append(event)
    print('  calls  median µs     p95 µs     p99 µs     max µs  worst ID      self µs    self CPU µs    off CPU µs     allocs       bytes      copied  tier  module')
    field = {'cpu': 'self_cpu_ns', 'wall': 'self_ns', 'bytes': 'bytes'}[args.sort]
    for (name, tier), group in sorted(groups.items(), key=lambda pair: -total(pair[1], field)):
        worst = max(group, key=lambda r: r['wall_ns'])
        times = sorted(r['wall_ns']/1000 for r in group)
        n = len(times)
        wall, cpu = total(group, 'self_ns')/1000, total(group, 'self_cpu_ns')/1000
        copies = '-' if group[0]['copied'] is None else total(group, 'copied')
        print(f"{n:7} {statistics.median(times):10.2f} {times[(95*n-1)//100]:10.2f} "
              f"{times[(99*n-1)//100]:10.2f} {times[-1]:10.2f} {worst['trace']:9} "
              f"{wall:12.2f} {cpu:14.2f} {max(0, wall-cpu):13.2f} "
              f"{total(group, 'allocations'):10} {total(group, 'bytes'):11} {copies:>11}  {tier}  {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('file')
    parser.add_argument('--by', choices=('module', 'operation'), default='module')
    parser.add_argument('--sort', choices=('cpu', 'wall', 'bytes'), default='cpu')
    parser.add_argument('--trace', type=int)
    args = parser.parse_args()
    events = list(rows(args.file, args.trace))
    if not events:
        parser.error('No matching completed spans')
    if args.trace is not None:
        timeline(events)
    else:
        rank(events, args)


if __name__ == '__main__':
    main()
