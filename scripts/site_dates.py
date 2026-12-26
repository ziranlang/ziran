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
LIBRARY = "Ten day and month shifts on Gregorian dates. Each result compares the shared civil module with the upstream library. Package imports and other library APIs are outside this comparison."
INFO = {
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
    "zoneinfo": (
        "zoneinfo",
        "Python",
        PY + "zoneinfo.html",
        "CPython 3.13.5",
        "The time module resolves local minutes using host zone data. Python zoneinfo supplies the reference instants for five zones, including gaps, folds and non-hour offsets. These checks do not exercise a Python ZoneInfo class in Ziran.",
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
        "Formatting, parts, ranges and option types. Examples cover selected locales.",
    ),
    "temporal": (
        "Temporal",
        "ECMAScript",
        "https://tc39.es/proposal-temporal/",
        TS,
        "Plain and zoned dates, times, durations, instants and option types.",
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
        "ISO week dates and UTC timestamp parsing and formatting at millisecond precision. Includes year boundaries and the 2038 transition.",
    ),
    "rfc3339": (
        "RFC 3339",
        "IETF",
        "https://www.rfc-editor.org/rfc/rfc3339#section-5.6",
        "RFC 3339 §5.6",
        "Numeric offsets, UTC, fractions and malformed timestamps. Fractions truncate to milliseconds. Leap seconds are outside this profile.",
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
        "https://git.waozi.xyz/ziran/time/src/commit/c8a4dc694c98b1078d6ed5c6e5372a46fb21beac/README.md",
        "ziran/time c8a4dc6",
        "Half-open interval lengths and elapsed time labels at second and minute boundaries.",
    ),
    "monotonic": (
        "Monotonic clock",
        "POSIX",
        "https://pubs.opengroup.org/onlinepubs/9799919799/functions/clock_gettime.html",
        "POSIX.1-2024",
        "The Linux host clock must return nonnegative safe integer milliseconds, never go backwards and advance during a sleep.",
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
        "Date-only daily, weekly, monthly and yearly occurrences compared with python-dateutil 2.9.0. Invalid dates are skipped. The input is a frequency, interval and index, without RRULE text or BY clauses.",
    ),
}
PREFIXES = {
    "calendar": "stdlib.calendar.",
    "python-time": "stdlib.time.",
    "js-date": "library/Date",
    "temporal": "library/Temporal",
    "intl-datetime": "library/Intl.",
}
TOTALS = {
    "date-fns": 10,
    "dayjs": 10,
    "luxon": 10,
    "dateutil": 10,
    "pendulum": 10,
    "gregorian": 140,
    "iso8601": 80,
    "rfc5545": 40,
    "intervals": 14,
    "rfc3339": 14,
    "zoneinfo": 18,
    "monotonic": 1,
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
            "gregorian.h",
            "zone.h",
            "clock.c",
            "clock-host.c",
            "clock-host.h",
            "tests/clock.ts",
        )
    }
    required.update(("tests/coverage/dates/run.py", "tests/coverage/dates/references.cjs"))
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
        if key == "zoneinfo":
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
    catalog["datetime"] = site.catalog_suite_card(
        "datetime", site.read_snapshot("datetime")["datetime"]
    )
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
