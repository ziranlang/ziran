# Dates and time coverage

Run from the SDK root on Linux. The Python comparison uses CPython 3.13.5,
python-dateutil 2.9.0 and the system IANA database (2026f in the saved run).
Node 22.24.0 runs the calendar library oracles. The TypeScript comparison
resolves its own Node 26.15.0 and TypeScript 7.0.2 pins.
The external comparisons require a C99 compiler with glibc 2.41, ICU 76.1
with CLDR 46.0 and development headers, Java 21.0.13.1, Go 1.27.4 and
Cargo with the locked Chrono 0.4.42 dependencies. Each engine reads the
same 17 epoch values. These are conversion checks, not language bindings.

```sh
refs=$(mktemp -d "$TMPDIR/date-oracles.XXXXXXXX")
npm install --prefix "$refs" --ignore-scripts --no-audit --no-fund date-fns@4.1.0 dayjs@1.11.13 luxon@3.6.1
python3 -m pip install --target "$refs" --no-deps pendulum==3.1.0 time-machine==3.6.0
PYTHONPATH="$refs" python3 tests/coverage/dates/run.py "$refs"
PYTHONPATH="$refs" python3 tests/coverage/dates/python_libraries.py
python3 tests/coverage/dates/js_libraries.py "$refs"
python3 tests/coverage/dates/python_dates.py
python3 tests/coverage/dates/zone_sweep.py
node --experimental-strip-types tests/coverage/dates/typescript.ts
python3 website/scripts/site_dates.py
PYTHONPATH=scripts python3 -m unittest test_site_dates
```

`run.py` compares applications importing the portable C99 time module with
independent library outputs and fixed boundary expectations. Repeated expressions
are executed once per host zone. The five library panels compare day and month
arithmetic and month boundaries. Separate API reports test package imports against CPython and Node. They count a member only when a runtime comparison exercises it. See [JavaScript library comparisons](js_libraries.md) for the reflection rules. The timezone
comparison checks local wall time resolution using the host's IANA data against
Python zoneinfo. Gaps must have no corresponding instant. Numeric timestamps use milliseconds. Text normalization
retains fractional digits and leap seconds. Recurrence tests include bounded
RRULE expansion with BY filters, invalid input and unreachable selections. The clock case checks ordering and progress, never an
absolute epoch.

Python and TypeScript panels retain every member of the relevant pinned
inventories. Type checks are separate from execution in each detail table.
Lua reuses the four operating system time entries from the saved language suite.
These focused results do not rewrite historical language-wide measurements.

The Python suite requires Linux with `es_PY.utf8` installed for the reference
interpreter. It compares complete calendar grids and formatted pages, including
week boundaries, localization and XML references in ASCII output. Calendar
formatting uses the existing C99 Gregorian arithmetic, Python date constructor,
iterators and codecs. CPython's PSF-licensed `calendar` module is the behavior
reference. The adapter keeps locale data per calendar and avoids changing the
host process locale. Supported profiles are C/POSIX, US English and Paraguayan
Spanish. These member counts do not certify every locale or integer subclass
operation.

Both setter probes pass an invalid clock ID. No system time is changed. The
Python pthread probe checks invalid input. `modules/time/tests/posix.ts` also
checks a live CPU clock for the calling thread at the provider boundary.

`python3 tests/coverage/dates/web.py` replays 882 comparisons against the saved
expectations on Linux and browser Wasm with a byte-identical ZX image. Use a
short temporary directory for Chromium's Unix socket. The local-zone and clock
checks need separate host fixtures. `sh tests/coverage/dates/android.sh` checks
all 3,652,059 dates in years 1–9999 in the native Gregorian core on the USB Moto
e6 play. It removes its test executable and does not install an app.

The separate `ZoneInfo` class inventory is checked against CPython's public
class attributes, the constructor and `ZoneInfoNotFoundError`. The Linux run
uses system TZif files and also tests a file-like input, gaps, folds and cache
invalidation. It does not measure module-level search path management.
`zone_sweep.py` also checks six UTC instants from 1900 through 2050 in each
installed zone. The local run covered 486 zones and 2,916 observations.

### Package comparison scope

The five package reports cover 1,065 named members. Each Python program with a
companion `.txt` file lists the public members exercised by its assertions or
printed results. The runner requires a nonempty match with CPython before it
records those members. The system python-dateutil package has no bundled zone
archive. The zoneinfo tests cover its empty archive behavior, while `tz.gettz`
reads installed TZif records. RRULE tests exclude BYEASTER and TZID parameters.
Pendulum clock travel is local to that adapter. Formatting tests cover selected
English, French and Spanish inputs. The JavaScript probes use English date-fns
patterns and standard Date instances. Luxon DateTime uses local time and UTC,
with separate tests for named zone queries. A passing name covers its recorded
inputs only.
