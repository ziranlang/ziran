"""Run the shared time implementation as ZX and freeze exact reference comparisons."""

import calendar
import datetime as dt
import hashlib
import json
import os
from pathlib import Path
import platform
import subprocess
import sys
import tempfile
from zoneinfo import ZoneInfo, TZPATH

from comparisons import ORACLES, references, precise

import recurrences
import dateutil
from dateutil import rrule
from dateutil.relativedelta import relativedelta
import pendulum
from importlib.metadata import version

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MODULE = ROOT / "modules/time"
ZONE_ROOT = Path("/usr/share/zoneinfo")
TZDATA = (ZONE_ROOT / "tzdata.zi").read_text().splitlines()[0].split()[-1]
ROWS = {}


def command(*args, zone="UTC", stdin=None):
    result = subprocess.run(
        args,
        cwd=ROOT,
        text=True,
        input=stdin,
        capture_output=True,
        env=dict(os.environ, TZ=zone, LC_ALL="C"),
        timeout=180,
    )
    if result.returncode:
        raise RuntimeError(result.stderr[-1300:])
    return result.stdout.splitlines()


def case(group, label, expression, expected, zone="UTC"):
    ROWS.setdefault(zone, []).append((group, label, expression, str(expected)))


def civil():
    shifts = [
        ("2024-01-31", "months", 1),
        ("2023-01-31", "months", 1),
        ("2024-02-29", "months", 12),
        ("2024-03-31", "months", -1),
        ("2024-11-30", "months", 15),
        ("2000-03-01", "days", -1),
        ("1900-02-28", "days", 1),
        ("2100-02-28", "days", 1),
        ("1999-12-31", "days", 1),
        ("1969-12-31", "days", 1),
    ]
    shifts += [(iso, unit, 0) for iso, _, _ in shifts for unit in ("start", "end")]
    js = json.loads(
        command("node", HERE / "references.cjs", sys.argv[1], stdin=json.dumps(shifts))[
            0
        ]
    )
    for (iso, unit, n), refs in zip(shifts, js, strict=True):
        d = dt.date.fromisoformat(iso)
        if unit in ("start", "end"):
            last = unit == "end"
            refs["dateutil"] = (d + relativedelta(day=31 if last else 1)).strftime(
                "%Y%m%d"
            )
            pd = pendulum.date(d.year, d.month, d.day)
            refs["pendulum"] = (
                pd.end_of("month") if last else pd.start_of("month")
            ).format("YYYYMMDD")
            day = f"t.zx_time_last_day({d.year},{d.month})" if last else "1"
            for key, value in refs.items():
                case(
                    key,
                    f"{iso} month {unit}",
                    f"civil.addDays({d:%Y%m%d}, {day} - {d.day})",
                    value,
                )
            continue
        refs["dateutil"] = (d + relativedelta(**{unit: n})).strftime("%Y%m%d")
        refs["pendulum"] = (
            pendulum.date(d.year, d.month, d.day).add(**{unit: n}).format("YYYYMMDD")
        )
        for key, value in refs.items():
            case(
                key,
                f"{iso} {n:+} {unit}",
                f"civil.add{unit.title()}({d:%Y%m%d}, {n})",
                value,
            )
    for year in (
        1,
        400,
        1582,
        1899,
        1900,
        1969,
        1970,
        1999,
        2000,
        2020,
        2021,
        2038,
        2100,
        2400,
        9999,
    ):
        case(
            "gregorian",
            f"February {year}",
            f"t.zx_time_last_day({year},2)",
            calendar.monthrange(year, 2)[1],
        )
        for month, day in [(1, 1), (2, 28), (3, 1), (12, 31)]:
            d = dt.date(year, month, day)
            code = int(d.strftime("%Y%m%d"))
            ordinal = (d - dt.date(1970, 1, 1)).days
            y, w, dow = d.isocalendar()
            case(
                "iso8601",
                "Week of " + str(d),
                f"civil.isoWeekDate({code})",
                y * 1000 + w * 10 + dow,
            )
            case(
                "gregorian",
                "Days from epoch " + str(d),
                f"t.zx_time_day_ordinal({code})",
                ordinal,
            )
            case(
                "gregorian",
                "Date from day " + str(ordinal),
                f"t.zx_time_calendar_date({ordinal})",
                code,
            )
    for date in (0, 19000229, 20241301, 20240431, 100000101):
        case("gregorian", f"Reject {date}", f"civil.addDays({date}, 0)", "NaN")
    for freq, start, step in [
        ("DAILY", 20240227, 2),
        ("WEEKLY", 20231228, 3),
        ("MONTHLY", 20240131, 1),
        ("MONTHLY", 20230130, 2),
        ("YEARLY", 20960229, 1),
    ]:
        rule = rrule.rrule(
            getattr(rrule, freq),
            dtstart=dt.datetime.strptime(str(start), "%Y%m%d"),
            interval=step,
            count=8,
        )
        for i, value in enumerate(rule):
            case(
                "rfc5545",
                f"{freq} from {start} every {step}, occurrence {i + 1}",
                f'civil.occurrence({start}, "{freq}", {step}, {i})',
                value.strftime("%Y%m%d"),
            )
    for a, b, c, d in [
        (1, 4, 4, 7),
        (0, 10, 8, 20),
        (-10, -2, -6, 5),
        (2, 8, 3, 6),
        (2, 2, 1, 4),
        (9, 11, 1, 2),
    ]:
        case(
            "intervals",
            f"[{a}, {b}) ∩ [{c}, {d})",
            f"civil.overlap({a},{b},{c},{d})",
            len(set(range(a, b)).intersection(range(c, d))),
        )
    for sec in (0, 59, 60, 61, 3599, 3600, 3661, 86400):
        minutes, seconds = divmod(sec, 60)
        hours, minute = divmod(minutes, 60)
        case(
            "intervals",
            f"Duration {sec} seconds",
            f"t.zx_time_duration_text({sec})",
            f"{hours}h {minute:02}m" if hours else f"{minutes}m {seconds:02}s",
        )


def stamps():
    epoch = dt.datetime(1970, 1, 1, tzinfo=dt.UTC)
    for ms in (
        -62135596800000,
        -1001,
        -1,
        0,
        1,
        999,
        951782400001,
        2147483647999,
        2147483648000,
        253402300799999,
    ):
        stamp = (
            (epoch + dt.timedelta(milliseconds=ms))
            .isoformat(timespec="milliseconds" if ms % 1000 else "seconds")
            .replace("+00:00", "Z")
        )
        case("iso8601", "Format " + str(ms), f"t.zx_time_format_utc({ms})", stamp)
        case("iso8601", "Parse " + stamp, f't.zx_time_parse_utc("{stamp}")', ms)
    for stamp in [
        "1969-12-31T23:59:59.9999Z",
        "1970-01-01T05:45:00+05:45",
        "2024-02-29t12:30:59.1z",
        "2000-02-29T23:59:59.12-03:30",
        "2038-01-19T03:14:08Z",
        "2025-12-31T23:59:59.123456789+14:00",
    ]:
        value = (dt.datetime.fromisoformat(stamp.upper()) - epoch) // dt.timedelta(
            milliseconds=1
        )
        case("rfc3339", stamp, f't.zx_time_parse_rfc3339("{stamp}")', value)
    for stamp in [
        "",
        "1900-02-29T00:00:00Z",
        "2024-01-01T00:00:00",
        "2024-01-01T00:00:00.Z",
        "2024-01-01T00:00:00+24:00",
        "2024-01-01T00:00:00-00:60",
        "2024-01-01T24:00:00Z",
        "2024-01-01T00:00:00Z!",
    ]:
        case(
            "rfc3339",
            "Reject " + repr(stamp),
            f't.zx_time_parse_rfc3339("{stamp}")',
            "NaN",
        )


def zones():
    for name, walls in {
        "America/New_York": [
            "2024-03-10T02:30",
            "2024-11-03T01:30",
            "2024-07-01T12:00",
        ],
        "Australia/Lord_Howe": ["2024-04-07T01:45", "2024-10-06T02:15"],
        "Asia/Kathmandu": ["2024-02-29T06:00"],
        "Pacific/Apia": ["2011-12-30T12:00"],
        "America/Asuncion": ["2024-01-01T10:00", "2026-06-15T10:00"],
    }.items():
        zone = ZoneInfo(name)
        for wall in walls:
            local = dt.datetime.fromisoformat(wall)
            for fold in (0, 1):
                instant = local.replace(tzinfo=zone, fold=fold).timestamp()
                valid = (
                    dt.datetime.fromtimestamp(instant, zone).replace(tzinfo=None)
                    == local
                )
                case(
                    "zoneinfo",
                    f"{name} {wall} fold {fold}",
                    f"t.zx_time_local_instant({local:%Y%m%d},{local.hour * 60 + local.minute},{fold})",
                    int(instant) if valid else "NaN",
                    name,
                )


def measure(versions):
    results = {}
    for zone, rows in ROWS.items():
        expressions = list(dict.fromkeys(row[2] for row in rows))
        with tempfile.TemporaryDirectory() as tmp:
            entry = Path(tmp) / "dates.ts"
            source = f'import * as civil from "{MODULE}/civil.c";\nimport * as t from "{MODULE}/time.c";\nimport {{print}} from "ziran";\n'
            # Small functions keep register use bounded even with large calendars.
            calls = []
            for i in range(0, len(expressions), 35):
                source += (
                    f"function part{i}() {{\n"
                    + "".join(f"print({e});\n" for e in expressions[i : i + 35])
                    + "}\n"
                )
                calls.append(f"part{i}();")
            entry.write_text(
                source + "export function main() {" + "".join(calls) + "}\n"
            )
            output = command("./ziran", "run", entry, zone=zone)
        actual = dict(zip(expressions, output, strict=True))
        for key, label, expr, expected in rows:
            observed = actual[expr]
            if expr.startswith("t.zx_time_normalize_"):
                expected, observed = json.dumps(expected), json.dumps(observed)
            results.setdefault(key, []).append(
                dict(label=label, expression=expr, expected=expected, actual=observed)
            )
    recurrences.main()
    for row in json.loads((HERE / "recurrence-results.json").read_text()):
        row["label"] += " · " + row["expression"].split('"')[3]
        results["rfc5545"].append(row)
    clock = "modules/time/tests/clock.ts"
    (marker,) = command("./ziran", "run", clock)
    results["monotonic"] = [
        dict(
            label="Safe integers, nondecreasing reads and progress after sleep",
            expression=clock,
            expected="PASS:time/clock",
            actual=marker,
        )
    ]
    posix = "modules/time/tests/posix.ts"
    (marker,) = command("./ziran", "run", posix)
    results["monotonic"].append(
        dict(
            label="Look up the current thread CPU clock and read it",
            expression=posix,
            expected="PASS:time/posix",
            actual=marker,
        )
    )
    sources = [
        HERE / "run.py",
        HERE / "comparisons.py",
        HERE / "recurrences.py",
        MODULE / "recurrence.c",
        *sorted(p for p in ORACLES.iterdir() if p.is_file()),
        HERE / "references.cjs",
        ROOT / clock,
        ROOT / posix,
        *(
            MODULE / name
            for name in (
                "civil.c",
                "time.c",
                "timestamps.h",
                "gregorian.h",
                "zone.h",
                "clock.c",
                "clock-host.c",
                "clock-host.h",
                "zone-file.h",
                "tzif.h",
            )
        ),
    ]
    inputs = {
        str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest()
        for p in sources
    }
    report = dict(
        tzdata=TZDATA,
        python=platform.python_version(),
        node=command("node", "--version")[0],
        inputs=inputs,
        engines=versions,
        results=results,
    )
    (HERE / "results.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2) + "\n"
    )
    errors = 0
    for key, rows in results.items():
        failed = [r for r in rows if r["actual"] != r["expected"]]
        print(key, len(rows), "failures", len(failed), failed[:1])
        errors += len(failed)
    if errors:
        raise SystemExit(f"{errors} time comparisons failed")


if __name__ == "__main__":
    if (
        platform.python_version(),
        dateutil.__version__.split("+")[0],
        version("pendulum"),
    ) != (
        "3.13.5",
        "2.9.0",
        "3.1.0",
    ):
        raise SystemExit("Check Python oracle versions in README.md")
    if Path(TZPATH[0]) != ZONE_ROOT:
        raise SystemExit("Use the host IANA database for both sides")
    civil()
    stamps()
    zones()
    precise(case)
    measure(references(command, case))
