"""Time validated static NDK math and libc comparisons, including startup and output."""

import argparse
import json
from pathlib import Path
import platform
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / 'coverage/compatibility'))
from native import inventory
from ndk_behavior import measure, record_moto


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report', type=Path, help='Save behavior evidence from the timed build')
    arm = parser.add_mutually_exclusive_group()
    arm.add_argument('--record-moto', type=Path, help='Measure only ARMv7 and save for a matching host run')
    arm.add_argument('--use-moto', type=Path, help='Verify and include ARMv7 measurements from --record-moto')
    arm.add_argument('--moto', action='store_true', help='Include the ARMv7 reference over USB ADB')
    probes = parser.add_mutually_exclusive_group()
    probes.add_argument('--records', action='store_true', help='Check DNS records and seeded generators')
    probes.add_argument('--io', action='store_true', help='Compare streams, option parsing and descriptor settings')
    probes.add_argument('--posix', action='store_true', help='Run the separate POSIX and libc probe')
    probes.add_argument('--extensions', action='store_true', help='Run the separate Bionic extension probe')
    args = parser.parse_args()
    if args.record_moto and args.report:
        parser.error('ARM-only measurements cannot produce a coverage report')
    pin = inventory('android-ndk', symbols=True)
    options = dict(extensions=args.extensions, posix=args.posix, io=args.io, records=args.records)
    if args.record_moto:
        record_moto(pin, args.record_moto, samples=9, **options)
        return
    report = measure(pin, samples=9, moto=args.moto, moto_capture=args.use_moto, **options)
    if report['failed']:
        raise SystemExit(f"{report['failed']} NDK mismatches. No timings saved.")
    if args.report:
        evidence = {key: value for key, value in report.items() if key != 'benchmark'}
        if any(options.values()):
            # The base asset already contains every ID. Pin this capture to
            # the same full inventory and store just its measured rows.
            evidence['results'] = [row for row in report['results'] if row['status'] != 'untested']
        args.report.write_text(json.dumps(evidence, separators=(',', ':')) + '\n')
    rows = report.pop('results')
    report['cases'] = sum(len(row.get('arguments', [])) for row in rows)
    report['host'] = platform.platform()
    report['metric'] = 'Launch to exit including stdout, one warmup then nine rotating rounds'
    if args.moto or args.use_moto:
        report['metric'] += '. ARMv7 measured separately including USB ADB transport'
    suffix = next(('-' + key for key, selected in options.items() if selected), '')
    output = HERE / f'android-ndk{suffix}.json'
    output.write_text(json.dumps(report, indent=2) + '\n')
    print(report['cases'], 'cases, median ns', report['benchmark']['median_ns'])


if __name__ == '__main__':
    main()
