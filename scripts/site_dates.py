"""Publish calendar API inventories separately from date behavior comparisons."""

from collections import Counter
from hashlib import sha256
from html import escape
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SITE = ROOT / "site"
DATA = ROOT / "tests/coverage/dates"
SOURCE = "https://git.waozi.xyz/ziran/ziran/src/branch/master/tests/coverage/dates"
PY = "https://docs.python.org/3.13/library/"
TS = "TypeScript 7.0.2 · Node 26.15.0"
LIBRARY = "Day and month shifts and month boundaries on Gregorian dates. Each result compares the shared civil module with the upstream library. See the separate API report for package imports and individual members."
UTC_CASES = "UTC date, day of year and ISO week for 17 Unix timestamps, including negative values and the signed 32-bit boundary."
INFO = {
    "c-time": (
        "C time.h",
        "C99",
        "https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1256.pdf",
        "C99 TC3 §7.23 · glibc 2.41",
        UTC_CASES,
    ),
    "java-time": (
        "java.time",
        "Java",
        "https://docs.oracle.com/en/java/javase/21/docs/api/java.base/java/time/package-summary.html",
        "Java 21.0.13.1",
        UTC_CASES,
    ),
    "go-time": ("Go time", "Go", "https://pkg.go.dev/time@go1.27.4", "Go 1.27.4", UTC_CASES),
    "chrono": (
        "Chrono",
        "Rust",
        "https://docs.rs/chrono/0.4.42/chrono/",
        "Chrono 0.4.42",
        UTC_CASES,
    ),
    "julian": (
        "Julian calendar",
        "ICU",
        "https://unicode-org.github.io/icu/userguide/datetime/calendar/",
        "ICU 76.1",
        "Julian civil dates and integer Julian day numbers for 17 UTC instants from 1582 through 9999.",
    ),
    "icu": (
        "Thai Buddhist calendar",
        "Unicode",
        "https://unicode-org.github.io/icu/userguide/datetime/calendar/",
        "ICU 76.1 · CLDR 46.0",
        "Thai Buddhist calendar year, month and day compared with ICU at 17 UTC instants.",
    ),
    "unix-time": (
        "Unix time and 2038",
        "Python",
        PY + "datetime.html",
        "CPython 3.13.5",
        "UTC text to Unix milliseconds and back across the epoch and signed and unsigned 32-bit boundaries.",
    ),
    "rfc9557": (
        "Annotated timestamps",
        "IETF",
        "https://www.rfc-editor.org/rfc/rfc9557",
        "RFC 9557",
        "Normalize the instant to UTC. Check annotation syntax, order, duplicates and critical flags. Critical named zones are rejected because this parser cannot verify their offsets.",
    ),
    "calendar": (
        "calendar",
        "Python",
        PY + "calendar.html",
        "CPython 3.13.5",
        "Calendar grids, iterators, day and month enums, exceptions and UTC conversions. Text and HTML output is compared in English and Paraguayan Spanish. Locale and encoding support is limited to the tested profiles and available codecs.",
    ),
    "python-time": (
        "time",
        "Python",
        PY + "time.html",
        "CPython 3.13.5",
        "Linux clock readings, timezone names, UTC conversion, struct_time, parsing and formatting. Clock setters and pthread_getcpuclockid are compared on error paths only. The host supports CPU clock lookup for the current thread.",
    ),
    "python-zoneinfo": (
        "ZoneInfo class",
        "Python",
        PY + "zoneinfo.html",
        "CPython 3.13.5",
        "Public ZoneInfo class members and ZoneInfoNotFoundError. Covers cache behavior, TZif streams, UTC conversion, ambiguous and missing local times on Linux with system zone files. Module search path and zone enumeration functions are outside this class inventory.",
    ),
    "zoneinfo": (
        "Local time resolution",
        "Python",
        PY + "zoneinfo.html",
        "CPython 3.13.5",
        "The time module resolves local minutes using host zone data. Python zoneinfo supplies the reference instants for five zones, including gaps, folds and non-hour offsets. The separate ZoneInfo class report tests the Python API.",
    ),
    "js-date": (
        "Date",
        "ECMAScript",
        "https://tc39.es/ecma262/multipage/numbers-and-dates.html#sec-date-objects",
        TS,
        "Date instances, constructor members and conversions.",
    ),
    "intl-datetime": (
        "Intl.DateTimeFormat",
        "ECMA-402",
        "https://tc39.es/ecma402/#datetimeformat-objects",
        TS,
        "Formatting, parts, ranges and option types for selected locales. The 13 part-type registry entries have declaration checks only.",
    ),
    "temporal": (
        "Temporal",
        "ECMAScript",
        "https://tc39.es/proposal-temporal/",
        TS,
        "Plain dates, times, durations, instants and option types. Zoned examples cover UTC, numeric offsets and named IANA zones using Linux system files. Cases include gaps, folds, historical offsets and future transitions.",
    ),
    "lua-time": (
        "Lua date and time",
        "Lua",
        "https://www.lua.org/manual/5.1/manual.html#5.8",
        "Lua 5.1.5",
        "Four OS library entries from the saved Lua comparison on ZX, native and browser Wasm.",
    ),
    "iso8601": (
        "ISO 8601",
        "ISO",
        "https://www.iso.org/standard/70907.html",
        "ISO 8601-1:2019",
        "Basic and extended ordinal and week dates, calendar dates and UTC timestamp parsing and formatting at millisecond precision. Includes year boundaries and the 2038 transition.",
    ),
    "rfc3339": (
        "RFC 3339",
        "IETF",
        "https://www.rfc-editor.org/rfc/rfc3339#section-5.6",
        "RFC 3339 §5.6",
        "Numeric offsets, UTC, fractions and malformed timestamps. Text normalization retains decimal digits and checks leap seconds against all 27 positive adjustments in IANA 2026f. Numeric results use milliseconds.",
    ),
    "gregorian": (
        "Gregorian calendar",
        "Python",
        PY + "calendar.html",
        "CPython 3.13.5",
        "Proleptic Gregorian day numbers and February lengths from year 1 to 9999, including century exceptions and invalid dates.",
    ),
    "intervals": (
        "Durations and intervals",
        "Ziran",
        "https://git.waozi.xyz/ziran/time/src/commit/5983022360b7a564bc539d33aac85aea2ab2fc7c/README.md",
        "ziran/time 5983022",
        "Half-open interval lengths and elapsed time labels at second and minute boundaries.",
    ),
    "monotonic": (
        "Monotonic and thread CPU clocks",
        "POSIX",
        "https://pubs.opengroup.org/onlinepubs/9799919799/functions/clock_gettime.html",
        "POSIX.1-2024",
        "The Linux host clock must return nonnegative safe integer milliseconds, never go backwards and advance during a sleep. A second probe resolves the calling thread’s CPU clock and checks that it can be read.",
    ),
    "date-fns": (
        "date-fns",
        "date-fns",
        "https://github.com/date-fns/date-fns/tree/v4.1.0",
        "date-fns 4.1.0",
        LIBRARY,
    ),
    "dayjs": (
        "Day.js",
        "Day.js",
        "https://github.com/iamkun/dayjs/tree/v1.11.13",
        "Day.js 1.11.13",
        LIBRARY,
    ),
    "luxon": (
        "Luxon",
        "Luxon",
        "https://github.com/moment/luxon/tree/3.6.1",
        "Luxon 3.6.1",
        LIBRARY,
    ),
    "dateutil": (
        "python-dateutil",
        "dateutil",
        "https://dateutil.readthedocs.io/en/stable/relativedelta.html",
        "python-dateutil 2.9.0",
        LIBRARY,
    ),
    "pendulum": (
        "Pendulum",
        "Pendulum",
        "https://github.com/python-pendulum/pendulum/tree/3.1.0",
        "Pendulum 3.1.0",
        LIBRARY,
    ),
    "rfc5545": (
        "iCalendar recurrence",
        "IETF",
        "https://www.rfc-editor.org/rfc/rfc5545#section-3.3.10",
        "RFC 5545 §3.3.10",
        "Date-only daily, weekly, monthly and yearly occurrences compared with python-dateutil 2.9.0. Invalid dates are skipped. Additional RRULE cases cover date and time frequencies, BY filters, limits and invalid rules.",
    ),
}
JS_LIBRARIES = {"date-fns": 250, "dayjs": 40, "luxon": 293}
PY_LIBRARIES = {"dateutil": 148, "pendulum": 334}
for package in JS_LIBRARIES | PY_LIBRARIES:
    title, tag, link, version, _ = INFO[package]
    note = (
        "JavaScript and TypeScript imports compared with Node under UTC and America/New_York. "
        "The inventory covers reflected names, excluding plugins, subpaths and overloads."
        if package in JS_LIBRARIES else
        "Python imports compared with CPython. The inventory includes exported names and public class members."
    )
    INFO[package + "-api"] = (title + " API", tag, link, version,
                              note + " A pass covers only the recorded inputs.")

PREFIXES = {
    "calendar": "stdlib.calendar.",
    "python-zoneinfo": "stdlib.zoneinfo.",
    "python-time": "stdlib.time.",
    "js-date": "library/Date",
    "temporal": "library/Temporal",
    "intl-datetime": "library/Intl.",
}
TOTALS = {
    "c-time": 51,
    "java-time": 51,
    "go-time": 51,
    "chrono": 51,
    "julian": 34,
    "icu": 17,
    "unix-time": 34,
    "rfc9557": 23,
    "date-fns": 30,
    "dayjs": 30,
    "luxon": 30,
    "dateutil": 30,
    "pendulum": 30,
    "gregorian": 140,
    "iso8601": 125,
    "rfc5545": 95,
    "intervals": 14,
    "rfc3339": 46,
    "zoneinfo": 18,
    "monotonic": 2,
}
STATES = {"pass": "Passed", "fail": "Failing", "untested": "Untested"}


def load(name):
    return json.loads((DATA / name).read_text())


def checked_results(data):
    if data["python"] != "3.13.5" or data["node"] != "v22.24.0":
        raise ValueError("Unexpected date reference engine version")
    if data["results"].keys() != TOTALS.keys() or not data["tzdata"]:
        raise ValueError("Incomplete dates measurement")
    required = {
        "modules/time/" + name
        for name in (
            "time.c",
            "civil.c",
            "timestamps.h",
            "recurrence.c",
            "gregorian.h",
            "zone.h",
            "clock.c",
            "clock-host.c",
            "clock-host.h",
            "zone-file.h",
            "tzif.h",
            "tests/clock.ts",
            "tests/posix.ts",
        )
    }
    required.update(("tests/coverage/dates/run.py", "tests/coverage/dates/references.cjs"))
    required.update("tests/coverage/dates/" + name for name in ("comparisons.py", "recurrences.py"))
    required.update(
        "tests/coverage/dates/oracles/" + name
        for name in (
            "Cargo.toml",
            "Cargo.lock",
            "chrono.rs",
            "dates.c",
            "dates.go",
            "Dates.java",
            "icu.c",
        )
    )
    if data["engines"] != {"go-time": "go1.27.4", "java-time": "21.0.13.1", "c-time": "glibc 2.41"}:
        raise ValueError("Unexpected native reference engine version")
    if required != data["inputs"].keys():
        raise ValueError("Missing date sources")
    for path, digest in data["inputs"].items():
        if sha256((ROOT / path).read_bytes()).hexdigest() != digest:
            raise ValueError(f"Remeasure dates after changes to {path}")
    for key, rows in data["results"].items():
        if len(rows) != TOTALS[key] or len({r["label"] for r in rows}) != len(rows):
            raise ValueError(f"Incomplete or duplicate {key} cases")
        if any(
            not all(isinstance(r[k], str) and r[k] for k in ("expression", "expected", "actual"))
            for r in rows
        ):
            raise ValueError(f"Missing observation in {key}")
    return data["results"]


def inventory(language, results):
    items = load(f"../{language}/inventory.json")["features"]
    if language == "typescript":
        items = [
            x
            for x in items
            if re.match(r"library/(Date|Temporal|Intl\.(Resolved)?DateTime)", x["id"])
        ]
    else:
        items = [x for x in items if x["category"] in ("calendar", "time")]
        items.extend({"id": "stdlib." + name} for name in load("zoneinfo_api.json")["zoneinfo_api"])
    ids = {x["id"] for x in items}
    if len(items) != len(ids) or not results.keys() <= ids:
        raise ValueError(f"Unknown or duplicate {language} date members")
    for item in items:
        name = item["id"]
        (key,) = [k for k, prefix in PREFIXES.items() if name.startswith(prefix)]
        if name not in results:
            yield (
                key,
                (
                    name.split("/", 1)[-1].removeprefix("stdlib."),
                    "untested",
                    "No recorded case",
                    "",
                ),
            )
            continue
        row = results[name]
        cases = row["cases"]
        if row["status"] not in ("pass", "fail") or not cases or len(set(cases)) != len(cases):
            raise ValueError(f"Invalid date evidence for {name}")
        kind = "ZX runtime"
        if language == "typescript":
            runtime = set(row["runtime"])
            if not runtime.issubset(cases):
                raise ValueError(f"Unknown runtime case for {name}")
            modes = {"ZX runtime" if case in runtime else "Type check" for case in cases}
            kind = " + ".join(sorted(modes))
        yield (
            key,
            (name.split("/", 1)[-1].removeprefix("stdlib."), row["status"], kind, ", ".join(cases)),
        )


def library_inventory(js, py):
    if set(js) != set(JS_LIBRARIES) or py["versions"] != {
        "python-dateutil": "2.9.0", "pendulum": "3.1.0"
    }:
        raise ValueError("Unexpected date library inventory or version")
    for key, total in JS_LIBRARIES.items():
        report = js[key]
        names, checks = report["members"], report["checks"]
        programs = report["programs"]
        if (programs.keys() != checks.keys() or report["version"] != INFO[key][3].split()[-1] or len(names) != total
                or len(set(names)) != total or checks.keys() - set(names)
                or any(type(n) is not int or n <= 0 for n in checks.values())):
            raise ValueError(f"Invalid {key} API evidence")
        for name in names:
            n = checks.get(name, 0)
            sources = programs.get(name, [])
            if n and (not sources or len(sources) != len(set(sources)) or any(
                path not in ("date_fns_calendar.js", "js_libraries.js", "date_fns_extra.js",
                             "date_fns_parse_extra.js", "luxon_extra.js") or not (DATA / path).is_file()
                for path in sources
            )):
                raise ValueError(f"Invalid {name} comparison program")
            yield key + "-api", (name, "pass" if n else "untested",
                                 "ZX runtime" if n else "No recorded case",
                                 f"{', '.join(sources)} · {n} comparisons" if n else "")
    counts = Counter()
    for name, record in py["members"].items():
        key, _, member = name.partition(".")
        cases = record["cases"]
        status = "pass" if cases else "untested"
        if (key not in PY_LIBRARIES or not member or record["status"] != status
                or not isinstance(cases, list) or len(cases) != len(set(cases))
                or any(not re.fullmatch(r"python_libraries_\w+", case)
                       or not (DATA / (case + ".py")).is_file() for case in cases)):
            raise ValueError(f"Invalid {name} API evidence")
        counts[key] += 1
        yield key + "-api", (name, status, "ZX runtime" if cases else "No recorded case",
                             ", ".join(cases))
    if counts != PY_LIBRARIES:
        raise ValueError("Incomplete Python library inventory")


def panels():
    rows = {k: [] for k in INFO}
    data = load("results.json")
    for key, entries in checked_results(data).items():
        for row in entries:
            status = "pass" if row["expected"] == row["actual"] else "fail"
            text = f"Expected {row['expected']} · observed {row['actual']}"
            rows[key].append((row["label"], status, row["expression"], text))
    for language in ("python", "typescript"):
        for key, row in inventory(language, load(language + "-results.json")):
            rows[key].append(row)
    for key, row in library_inventory(load("js_libraries_inventory.json"), load("python_libraries.json")):
        rows[key].append(row)
    lua = [
        x
        for p in (SITE / "assets/coverage/lua").glob("features-*.json")
        for x in json.loads(p.read_text())
    ]
    for name in ("os.clock", "os.date", "os.difftime", "os.time"):
        (item,) = [x for x in lua if x["id"] == "library/" + name]
        rows["lua-time"].append((name, item["status"], "Lua suite", ", ".join(item["cases"])))
    for key, entries in rows.items():
        title, tag, href, version, note = INFO[key]
        if key in ("zoneinfo", "python-zoneinfo", "temporal"):
            version += " · IANA " + data["tzdata"]
        if key in TOTALS:
            scope = version + " · cases"
            note += " Counts cover only these ZX behavior cases on Linux."
        else:
            scope = version + " · APIs"
            if key in ("temporal", "js-date", "intl-datetime"):
                note += " Type checks verify accepted and rejected programs. Only rows marked ZX runtime execute the API."
        counts = Counter(row[1] for row in entries)
        if not entries or counts.keys() - STATES.keys():
            raise ValueError(f"Invalid date panel {key}")
        yield key, title, tag, href, scope, note, entries, tuple(counts[s] for s in STATES)


def publish(catalog, card, tag, page, ring):
    for key, title, ref, href, scope, note, entries, counts in panels():
        url = "/coverage/" + key

        def link(state, text):
            return f'<a href="{url}#{key}-{state}">{text}</a>'

        catalog[key] = card(
            key,
            title,
            counts,
            tag_anchor=tag(key, href, scope),
            category="Dates & time",
            scope=scope,
            url=url,
            link=link,
            examples="/core/time" if key in TOTALS else None,
            blob=" ".join((title, ref, scope, "Dates & time", key)),
        )
        body = []
        for state, label in STATES.items():
            selected = [r for r in entries if r[1] == state]
            if not selected:
                continue
            body.append(f'<h2 id="{key}-{state}">{label} · {len(selected)}</h2>')
            headings = (
                ("Case", "ZX operation", "Result")
                if key in TOTALS
                else ("Member", "Check", "Case IDs")
            )
            header = "".join(f'<th scope="col">{h}</th>' for h in headings)
            table = "".join(
                f'<tr><th scope="row">{escape(name)}</th><td data-label="{headings[1]}">{escape(operation)}</td><td data-label="{headings[2]}">{escape(detail)}</td></tr>'
                for name, _, operation, detail in selected
            )
            body.append(
                f'<div class="table-wrap"><table class="inventory"><thead><tr>{header}</tr></thead><tbody>{table}</tbody></table></div>'
            )
        source = "/coverage/lua" if key == "lua-time" else SOURCE
        content = f'''<section><div class="suite-overview"><div><h1>{escape(title)}</h1>
        <p><strong>{counts[0]} / {len(entries)} passed</strong> · {counts[1]} failing · {counts[2]} untested</p>
        <p>{escape(note)}</p><nav class="report-links"><a href="/coverage#time">Dates &amp; time</a>
        <a href="{escape(href)}">{escape(scope)}</a><a href="{source}">Test evidence</a></nav></div>
        {ring(key, title, counts)}</div>{"".join(body)}</section>'''
        page(key, title + " coverage", scope, content)


def refresh():
    import site_coverage as site

    index = SITE / "coverage.html"
    catalog = {}
    for match in re.finditer(
        r'<article\s+id="([\w-]+)-card"[^>]*class="standard-card catalog-card".*?</article>',
        index.read_text(),
        re.S,
    ):
        catalog[match[1]] = match[0]
    # Rebuild language cards from their own saved reports. A focused date run
    # must never replace language totals or their measurement timestamps.
    for name in ("datetime", *site.GROUPS["languages"][1]):
        snapshot = site.read_snapshot(name)
        catalog[name] = site.catalog_suite_card(name, snapshot[name], snapshot["measurements"][name])
    publish(
        catalog, site.catalog_card, site.reference_tag_anchor, site.write_page, site.coverage_ring
    )
    if set(catalog) != {k for _, keys in site.GROUPS.values() for k in keys}:
        raise ValueError("Coverage catalog changed, use the full renderer")
    site.write_page(
        "",
        "Compatibility coverage",
        "Capabilities grouped by function, with results per upstream reference and runnable examples in six languages.",
        site.catalog_page(catalog),
        catalog_head=site.CATALOG_STYLES,
    )
    p = SITE / "sitemap.xml"
    text = p.read_text()
    marker = "  <url><loc>https://ziran-lang.org/coverage</loc></url>\n"
    links = set(
        re.findall(r"  <url><loc>https://ziran-lang.org/coverage/[^<]+</loc></url>\n", text)
    )
    text = re.sub(r"  <url><loc>https://ziran-lang.org/coverage/[^<]+</loc></url>\n", "", text)
    links.update(f"  <url><loc>https://ziran-lang.org/coverage/{key}</loc></url>\n" for key in INFO)
    p.write_text(text.replace(marker, marker + "".join(sorted(links))))
    subprocess.run(
        [
            ROOT / "node_modules/.bin/prettier",
            "--write",
            index,
            *(SITE / "coverage" / f"{k}.html" for k in INFO),
        ],
        check=True,
    )


if __name__ == "__main__":
    refresh()
