"""Time validated x86-64 NDK math comparisons, including startup and output."""

import json
from pathlib import Path
import platform
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / 'coverage/compatibility'))
from native import inventory
from ndk_behavior import measure


def main():
    report = measure(inventory('android-ndk', symbols=True), samples=9)
    if report['failed']:
        raise SystemExit(f"{report['failed']} NDK mismatches. No timings saved.")
    rows = report.pop('results')
    report['calls'] = sum(len(row.get('arguments', [])) for row in rows)
    report['host'] = platform.platform()
    report['metric'] = 'Launch to exit including stdout, one warmup then nine rotating rounds'
    output = HERE / 'android-ndk.json'
    output.write_text(json.dumps(report, indent=2) + '\n')
    print(report['calls'], 'calls, median ns', report['benchmark']['median_ns'])


if __name__ == '__main__':
    main()
