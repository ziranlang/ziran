"""Compare specific Python standard-library operations on Linux ZX and CPython."""

import json
import os
from pathlib import Path
import platform
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CASES = {
    "civil_boundaries": [
        *("calendar." + k for k in "isleap leapdays weekday monthrange monthcalendar".split()),
        "time.gmtime",
        "time.strftime",
        *("time.struct_time.tm_" + k for k in "year mon mday wday yday hour min sec isdst".split()),
    ],
    "calendar_settings": [
        "calendar." + k
        for k in "MONDAY TUESDAY WEDNESDAY THURSDAY FRIDAY SATURDAY SUNDAY JANUARY FEBRUARY MARCH APRIL MAY JUNE JULY AUGUST SEPTEMBER OCTOBER NOVEMBER DECEMBER firstweekday setfirstweekday monthcalendar timegm".split()
    ],
    "monthrange_repr": ["calendar.monthrange"],
    "clock_utc": [
        "time.gmtime",
        "time.strftime",
        "time.time",
        "time.time_ns",
        "time.asctime",
        "time.struct_time.tm_zone",
        "time.struct_time.tm_gmtoff",
    ],
    "clock_fields": ["time.struct_time", "time.ctime", "time.asctime"],
    "clocks": [
        "time." + k
        for k in "perf_counter perf_counter_ns process_time process_time_ns sleep monotonic monotonic_ns localtime mktime timezone altzone daylight".split()
    ],
    "clock_struct": [
        "time.struct_time." + k for k in "n_fields n_sequence_fields n_unnamed_fields".split()
    ],
    "sequence": ["time.struct_time.count", "time.struct_time.index"],
    "clock_calendar": ["time.strptime", "time.strftime"],
    "clock_parse": ["time.strptime"],
    "clock_format": ["time.strftime"],
}


def main():
    if platform.python_implementation() != "CPython" or platform.python_version() != "3.13.5":
        raise SystemExit("Expected CPython 3.13.5")
    env = dict(os.environ, TZ="UTC", LC_ALL="C", PYTHONHASHSEED="0")
    results = {}
    for case, targets in CASES.items():
        source = HERE.parent / "python/programs" / (case + ".py")
        if case in ("monthrange_repr", "calendar_settings", "sequence"):
            source = HERE / (case + ".py")

        def run(*cmd):
            return subprocess.run(
                [*cmd, source],
                cwd=ROOT,
                env=env,
                text=True,
                capture_output=True,
                timeout=120,
                check=True,
            ).stdout

        expected = run(sys.executable, "-I")
        actual = run("./ziran", "run")
        if not expected or actual != expected:
            print(f"{case}: expected {expected[:240]!r}, saw {actual[:240]!r}")
        for target in targets:
            row = results.setdefault("stdlib." + target, {"status": "pass", "cases": []})
            row["cases"].append(case)
            if not expected or actual != expected:
                row["status"] = "fail"
    (HERE / "python-results.json").write_text(json.dumps(results, indent=2, sort_keys=True) + "\n")
    print(
        f"{len(results)} Python time/calendar members compared with CPython across {len(CASES)} programs"
    )

    if any(r["status"] != "pass" for r in results.values()):
        raise SystemExit("Date and time behavior differs from CPython")


if __name__ == "__main__":
    main()
