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


TEXT = ("TextCalendar", "LocaleTextCalendar")
HTML = ("HTMLCalendar", "LocaleHTMLCalendar")
FORMATS = "formatday formatweekday formatweek formatweekheader formatmonthname formatmonth formatyear"


def members(classes, names):
    return [f"calendar.{cls}.{name}" for cls in classes for name in names.split()]


CLASSES = ("Calendar", *TEXT, *HTML)
CASES["calendar_grid"] = ["calendar." + cls for cls in CLASSES] + members(
    CLASSES,
    "firstweekday getfirstweekday setfirstweekday iterweekdays itermonthdays itermonthdays2 "
    "itermonthdays3 itermonthdays4 itermonthdates monthdayscalendar monthdays2calendar "
    "monthdatescalendar yeardayscalendar yeardays2calendar yeardatescalendar",
)
CASES["calendar_text"] = members(TEXT, FORMATS + " prweek prmonth pryear")
CASES["calendar_html"] = members(
    HTML,
    FORMATS + " formatyearpage cssclass_month cssclass_month_head cssclass_noday "
    "cssclass_year cssclass_year_head cssclasses cssclasses_weekday_head",
)
CASES["calendar_module"] = [
    "calendar." + name
    for name in "day_name day_abbr month_name month_abbr weekheader month calendar prmonth prcal".split()
]
CASES["calendar_validation"] = [
    "calendar.setfirstweekday", "calendar.monthrange", "calendar.IllegalMonthError",
    "calendar.IllegalWeekdayError", "calendar.TextCalendar.formatmonth",
    "calendar.TextCalendar.monthdayscalendar", "calendar.TextCalendar.yeardayscalendar",
    "calendar.TextCalendar.itermonthdays",
]
for group in ("calendar_types", "time_extra", "zoneinfo_api"):
    CASES.update(json.loads((HERE / (group + ".json")).read_text()))


def main():
    if platform.python_implementation() != "CPython" or platform.python_version() != "3.13.5":
        raise SystemExit("Expected CPython 3.13.5")
    env = dict(os.environ, TZ="UTC", LC_ALL="C", PYTHONHASHSEED="0")
    results = {}
    for case, targets in CASES.items():
        source = HERE / (case + ".py")
        if not source.is_file():
            source = HERE.parent / "python/programs" / (case + ".py")

        def run(*cmd):
            result = subprocess.run(
                [*cmd, source],
                cwd=ROOT,
                env=env,
                text=True,
                capture_output=True,
                timeout=120,
            )
            if result.returncode:
                raise SystemExit(f"{case} ({cmd[0]}): {result.stderr[-1000:]}")
            return result.stdout

        expected = run(sys.executable, "-I")
        actual = run("./ziran", "run")
        if not expected or actual != expected:
            at = next((i for i, (a, b) in enumerate(zip(expected, actual)) if a != b),
                      min(len(expected), len(actual)))
            print(f"{case} at {at}: expected {expected[at:at+120]!r}, saw {actual[at:at+120]!r}")
        for target in targets:
            row = results.setdefault("stdlib." + target, {"status": "pass", "cases": []})
            row["cases"].append(case)
            if not expected or actual != expected:
                row["status"] = "fail"
    inventory = json.loads((HERE.parent / "python/inventory.json").read_text())
    names = {item["id"] for item in inventory["features"] if item["category"] in ("calendar", "time")}
    from zoneinfo import ZoneInfo
    names.update({"stdlib.zoneinfo.ZoneInfo", "stdlib.zoneinfo.ZoneInfoNotFoundError"})
    names.update("stdlib.zoneinfo.ZoneInfo." + name for name in dir(ZoneInfo) if not name.startswith("_"))
    if results.keys() != names:
        raise SystemExit(f"Date case inventory mismatch: {sorted(names ^ results.keys())}")
    (HERE / "python-results.json").write_text(json.dumps(results, indent=2, sort_keys=True) + "\n")
    print(
        f"{len(results)} Python calendar, time and ZoneInfo members compared with CPython across {len(CASES)} programs"
    )

    if any(r["status"] != "pass" for r in results.values()):
        raise SystemExit("Date and time behavior differs from CPython")


if __name__ == "__main__":
    main()
