"""Independent date conversions using pinned native reference engines."""

import datetime as dt
from pathlib import Path
import tempfile

ORACLES = Path(__file__).resolve().parent / "oracles"
STAMPS = [
    -12219292800,
    -2203977600,
    -2147483649,
    -2147483648,
    -86401,
    -1,
    0,
    1,
    951782400,
    1609459200,
    1709164800,
    2147483647,
    2147483648,
    2147483649,
    4107542400,
    4294967296,
    253402300799,
]


def references(command, case):
    raw = "".join(f"{s}\n" for s in STAMPS)
    with tempfile.TemporaryDirectory() as temp:
        tmp = Path(temp)
        command("cc", "-std=c99", ORACLES / "dates.c", "-o", tmp / "dates")
        command(
            "cc",
            "-std=c99",
            ORACLES / "icu.c",
            "-licui18n",
            "-licuuc",
            "-o",
            tmp / "icu",
        )
        command(
            "cargo",
            "build",
            "--locked",
            "-j1",
            "--target-dir",
            tmp / "cargo",
            "--manifest-path",
            ORACLES / "Cargo.toml",
        )
        engines = {
            "c-time": [tmp / "dates"],
            "java-time": ["java", ORACLES / "Dates.java"],
            "go-time": ["go", "run", ORACLES / "dates.go"],
            "chrono": [tmp / "cargo/debug/calendar-reference"],
        }
        for name, argv in engines.items():
            rows = command(*argv, stdin=raw)
            for seconds, row in zip(STAMPS, rows, strict=True):
                date, ordinal, week = map(int, row.split())
                code = f"t.zx_time_calendar_date({seconds // 86400})"
                case(name, f"{seconds} UTC date", code, date)
                case(
                    name, f"{seconds} day of year", f"civil.dayOfYear({code})", ordinal
                )
                case(name, f"{seconds} ISO week", f"civil.isoWeekDate({code})", week)
        version, *rows = command(tmp / "icu", stdin=raw)
        if version != "76.1 46.0":
            raise ValueError("Expected ICU 76.1 and CLDR 46.0")
        for seconds, row in zip(STAMPS, rows, strict=True):
            j, b, n = map(int, row.split())
            date = dt.datetime.fromtimestamp(seconds, dt.UTC).date()
            code = date.strftime("%Y%m%d")
            case(
                "julian",
                f"{seconds} UTC Julian calendar",
                f"civil.julianDate({code})",
                j,
            )
            case(
                "julian",
                f"{seconds} UTC Julian day",
                f"civil.julianDayNumber({code})",
                n,
            )
            case(
                "icu",
                f"{seconds} UTC Buddhist calendar",
                f"civil.buddhistDate({code})",
                b,
            )
            stamp = (
                dt.datetime.fromtimestamp(seconds, dt.UTC)
                .isoformat()
                .replace("+00:00", "Z")
            )
            case(
                "unix-time",
                stamp,
                f't.zx_time_parse_rfc3339("{stamp}") / 1000',
                seconds,
            )
            case(
                "unix-time",
                f"UTC at {seconds}",
                f"t.zx_time_format_utc({seconds * 1000})",
                stamp,
            )
    return {
        "go-time": command("go", "version")[0].split()[2],
        "java-time": command("java", "--version")[0].split()[1],
        "c-time": command("getconf", "GNU_LIBC_VERSION")[0],
    }


def precise(case):
    for date in (
        dt.date(1582, 10, 15),
        dt.date(1900, 3, 1),
        dt.date(2000, 2, 29),
        dt.date(2021, 1, 3),
        dt.date(2024, 12, 30),
        dt.date.max,
    ):
        for fmt in ("%Y%m%d", "%Y-%m-%d", "%Y%j", "%Y-%j", "%GW%V%u", "%G-W%V-%u"):
            text = date.strftime(fmt)
            case(
                "iso8601",
                text,
                f't.zx_time_parse_iso_date("{text}")',
                date.strftime("%Y%m%d"),
            )
    for text in (
        "2021-W53-1",
        "2024-W00-1",
        "2024-W12-0",
        "1900-366",
        "2024-000",
        "2023-02-29",
        "20240012",
        "2024-W012",
        "9999-W52-7",
    ):
        case("iso8601", "Reject " + text, f't.zx_time_parse_iso_date("{text}")', "NaN")
    for line in Path("/usr/share/zoneinfo/leapseconds").read_text().splitlines():
        if not line.startswith("Leap\t"):
            continue
        date = dt.datetime.strptime(" ".join(line.split()[1:4]), "%Y %b %d").date()
        stamp = f"{date}T23:59:60.123456789Z"
        case("rfc3339", stamp, f't.zx_time_normalize_rfc3339("{stamp}")', stamp)
    for text, expected in [
        ("2017-01-01T05:44:60.123456789+05:45", "2016-12-31T23:59:60.123456789Z"),
        ("1990-12-31T15:59:60-08:00", "1990-12-31T23:59:60Z"),
        ("2016-12-31T23:59:60+01:00", ""),
        ("2024-12-31T23:59:60Z", ""),
        (
            "1970-01-01T00:00:00.0000000000001+00:01",
            "1969-12-31T23:59:00.0000000000001Z",
        ),
    ]:
        case("rfc3339", text, f't.zx_time_normalize_rfc3339("{text}")', expected)
    for suffix in [
        "[Europe/Paris]",
        "[UTC]",
        "[+01:00]",
        "[!+01:00]",
        "[u-ca=gregory]",
        "[Asia/Tokyo][!u-ca=iso8601]",
        "[knort=blargel]",
        "[u-ca=chinese][u-ca=japanese]",
        "[!UTC]",
        "[!+02:00]",
        "[!Europe/Paris]",
        "[!knort=blargel]",
        "[!u-ca=gregory][u-ca=iso8601]",
        "[u-ca=gregory][!u-ca=iso8601]",
        "[UTC][Asia/Tokyo]",
        "[u-ca=iso8601][UTC]",
        "[a=b-]",
        "[_test=ok]",
        "[../UTC]",
        "[bad//zone]",
        "[]",
        "[UTC",
        "[+25:00]",
    ]:
        text = "2022-07-08T00:14:07+01:00" + suffix
        valid = suffix in {
            "[Europe/Paris]",
            "[UTC]",
            "[+01:00]",
            "[!+01:00]",
            "[u-ca=gregory]",
            "[Asia/Tokyo][!u-ca=iso8601]",
            "[knort=blargel]",
            "[u-ca=chinese][u-ca=japanese]",
        }
        case(
            "rfc9557",
            text,
            f't.zx_time_normalize_ixdtf("{text}")',
            "2022-07-07T23:14:07Z" if valid else "",
        )
