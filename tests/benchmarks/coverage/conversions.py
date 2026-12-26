"""Feed the coverage suite's UTC instants to each already compiled calendar engine."""

import json

from comparisons import ORACLES, STAMPS


def conversions(bench, execute, versions):
    work = bench.work
    sdk = ORACLES.parents[3]
    pins = json.loads((ORACLES.parent / "results.json").read_text())["engines"]
    installed = {
        "go-time": execute(["go", "version"]).decode().split()[2],
        "java-time": execute(["java", "--version"]).decode().split()[1],
        "c-time": execute(["getconf", "GNU_LIBC_VERSION"]).decode().strip(),
    }
    if installed != pins:
        raise ValueError(f"Expected {pins}, found {installed}")
    versions.update(installed)
    versions["chrono"] = "0.4.42"
    execute(["cc", "-std=c99", "-O2", ORACLES / "dates.c", "-o", work / "dates"])
    execute(
        ["cc", "-std=c99", "-O2", ORACLES / "icu.c", "-licui18n", "-licuuc", "-o", work / "icu"]
    )
    execute(["javac", "-d", work, ORACLES / "Dates.java"])
    execute(["go", "build", "-p", "1", "-o", work / "dates-go", ORACLES / "dates.go"])
    execute(
        [
            "cargo",
            "build",
            "--release",
            "--locked",
            "-j1",
            "--target-dir",
            work / "cargo",
            "--manifest-path",
            ORACLES / "Cargo.toml",
        ]
    )
    versions["icu_cldr"] = execute([work / "icu"], data=b"").decode().strip()
    if versions["icu_cldr"] != "76.1 46.0":
        raise ValueError("Expected ICU 76.1 and CLDR 46.0")
    raw = "".join(f"{s}\n" for s in STAMPS).encode()
    for name, command in {
        "c-time": [work / "dates"],
        "java-time": ["java", "-cp", work, "Dates"],
        "go-time": [work / "dates-go"],
        "chrono": [work / "cargo/release/calendar-reference"],
        "icu": [work / "icu"],
    }.items():
        ordinal = "civil.dayOfYear(date)"
        if name == "c-time":
            ordinal = f'String({ordinal}).padStart(3, "0")'
        fields = f"date, {ordinal}, civil.isoWeekDate(date)"
        if name == "icu":
            fields = "civil.julianDate(date), civil.buddhistDate(date), civil.julianDayNumber(date)"
        source = work / "convert.ts"
        source.write_text(f'''import * as civil from "{sdk}/modules/time/civil.c";
import * as t from "{sdk}/modules/time/time.c";
import {{timestamps}} from "{sdk}/tests/benchmarks/coverage/stdin.c";
import {{print}} from "ziran";
export function main() {{
  for (const stamp of timestamps()) {{
    const date = t.zx_time_calendar_date(Math.floor(stamp / 86400));
    print({fields});
  }}
}}
''')
        bench.case(
            "conversions",
            name,
            source,
            command,
            data=raw,
            header=b"76.1 46.0\n" if name == "icu" else b"",
        )
