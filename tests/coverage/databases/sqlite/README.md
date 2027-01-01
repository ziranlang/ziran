# SQLite coverage

Run these commands from the SDK checkout with `build/libzx.a` built.

```sh
python3 -B modules/sqlite/build-linux.py
python3 -B tests/coverage/databases/sqlite/run.py
python3 -B website/scripts/site_databases.py
python3 -B -m unittest discover -s website/scripts -p test_coverage_catalog.py
```

The first builds SQLite 3.50.4 with its optional extensions into `modules/sqlite/build/linux`
after it checks the source and archive hashes. Every check counts once, with that library.
`run.py` compiles the checked-out module and its Linux file provider and invokes registered
natives and bound methods with ZX values. Each
case has its own process and temporary directory. A failed SQL assertion or
SQLite error is a result. A failed build or inventory audit stops regeneration.

`cases.txt` and `extensions.txt` pin the inventory independently of what the host enables. Its units
are the [SQL language topics](https://sqlite.org/lang.html), statement families
in the [3.50.4 grammar](https://github.com/sqlite/sqlite/blob/version-3.50.4/src/parse.y),
additional clauses and expressions, documented built-in functions by family and
name (including aliases), [pragmas](https://sqlite.org/pragma.html), selected
optional virtual tables, and the functions of FTS, R-Tree and Geopoly. Overloads share a row. This does not enumerate every
syntax permutation, CLI extension, C API, or third-party module. The adapter's
public declarations and registrations must agree. Runtime function and pragma
lists check for omissions independently of the behavioral results.

A pass covers the displayed example on Linux. The runner requires a probe for
every entry. `REASONS` in `run.py` names the pragmas that a release build on Linux
cannot have. They stay in the results as failures, with the cause. Input hashes use paths relative to the SDK repository root.

Each process runs in its own database directory. The runner builds `extension.c`
in the parent temporary directory and loads it through SQL. Only this case runs as an
app whose `ziran.toml` sets `native_extensions = "sqlite"`, with the option
`nativeExtensions` of `openAt`. Debug pragmas
must emit their expected diagnostics, since SQLite silently ignores unknown
pragmas. `shrink_memory` must reduce the connection's measured page cache and
preserve the stored blob length. `optimize` must produce index statistics.

## Libraries without extensions

An app on Linux uses the SQLite library of the computer, which can lack extensions. So the
runner repeats every check with a second SQLite 3.50.4 under `$SQLITE_HOME` (default
`~/.local/sqlite3`), built with the math functions as its only option. It stores the checks
that fail only there, with their messages, as `without_extensions` in `results.json`. They
do not change the totals. For example, CREATE VIRTUAL TABLE and MATCH use FTS5 and fail
without it. The runner checks which shared library each probe loads.

The function audit excludes native pointer exchange and Geopoly debug controls.
