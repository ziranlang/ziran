"""Time validated static NDK math and libc comparisons, including startup and output."""

import argparse
import json
from pathlib import Path
import platform
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / 'coverage/compatibility'))
from native import inventory
from ndk_behavior import measure


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--report', type=Path, help='Save behavior evidence from the timed build')
    parser.add_argument('--moto', action='store_true', help='Include the ARMv7 reference over USB ADB')
    parser.add_argument('--extensions', action='store_true', help='Run the separate Bionic extension probe')
    args = parser.parse_args()
    report = measure(inventory('android-ndk', symbols=True), samples=9, moto=args.moto,
                     extensions=args.extensions)
    if report['failed']:
        raise SystemExit(f"{report['failed']} NDK mismatches. No timings saved.")
    if args.report:
        evidence = {key: value for key, value in report.items() if key != 'benchmark'}
        if args.extensions:
            # The base asset already contains every ID. Pin this capture to
            # the same full inventory and store just its measured rows.
            evidence['results'] = [row for row in report['results'] if row['status'] != 'untested']
        args.report.write_text(json.dumps(evidence, separators=(',', ':')) + '\n')
    rows = report.pop('results')
    report['cases'] = sum(len(row.get('arguments', [])) for row in rows)
    report['host'] = platform.platform()
    report['metric'] = 'Launch to exit including stdout, one warmup then nine rotating rounds'
    if args.moto:
        report['metric'] += '. ARMv7 measured separately including USB ADB transport'
    output = HERE / ('android-ndk-extensions.json' if args.extensions else 'android-ndk.json')
    output.write_text(json.dumps(report, indent=2) + '\n')
    print(report['cases'], 'cases, median ns', report['benchmark']['median_ns'])


if __name__ == '__main__':
    main()
