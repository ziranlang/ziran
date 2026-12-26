"""Compare UTC conversions across the installed system TZif tree."""

from pathlib import Path
import subprocess
import sys
import tempfile
from zoneinfo import TZPATH, available_timezones

ROOT = Path(__file__).resolve().parents[3]
# Dates before and after the epoch and beyond the signed 32-bit boundary.
STAMPS = (-2208988800, 0, 1704067200, 1719792000, 2524608000, 2540246400)


def programs():
    zones = sorted(
        key for key in available_timezones() if any((Path(base) / key).is_file() for base in TZPATH)
    )
    if not zones:
        raise ValueError("No system zones")
    for start in range(0, len(zones), 40):
        keys = zones[start : start + 40]
        yield start, len(keys), f"""from datetime import datetime
from zoneinfo import ZoneInfo
for key in {keys!r}:
    zone = ZoneInfo(key)
    for stamp in {STAMPS!r}:
        local = datetime.fromtimestamp(stamp, zone)
        print(key, stamp, local.isoformat(), local.fold, local.tzname(), local.dst(), int(local.timestamp()))
"""


def main():
    failures = []
    total = 0
    with tempfile.TemporaryDirectory() as folder:
        source = Path(folder) / "sweep.py"
        for _, count, program in programs():
            total += count
            source.write_text(program)

            def observe(*cmd):
                return subprocess.check_output(
                    [*cmd, source], cwd=ROOT, text=True, timeout=120
                ).splitlines()

            reference = observe(sys.executable, "-I")
            if len(reference) != count * len(STAMPS):
                raise ValueError("Missing CPython observations")
            failures.extend(
                (a, b) for a, b in zip(reference, observe("./ziran", "run"), strict=True) if a != b
            )
    print(
        f"{total} zones, {total * len(STAMPS)} observations, {len(failures)} mismatches"
    )
    for pair in failures[:8]:
        print(pair)
    if failures:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
