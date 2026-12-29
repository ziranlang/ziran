# SQLite coverage

Run `python3 tests/coverage/databases/sqlite/run.py` from the SDK checkout with
`build/libzx.a` built and SQLite 3.50.4 installed under `$SQLITE_HOME` (default
`~/.local/sqlite3`). The runner compiles the checked-out adapter and Linux file
provider and invokes registered natives and bound methods with ZX values. Each
case has its own process and temporary directory. A failed SQL assertion or
SQLite error is a result. A failed build or inventory audit stops regeneration.

`cases.txt` pins the inventory independently of what the host enables. Its units
are the [SQL language topics](https://sqlite.org/lang.html), statement families
in the [3.50.4 grammar](https://github.com/sqlite/sqlite/blob/version-3.50.4/src/parse.y),
additional clauses and expressions, documented built-in functions by family and
name (including aliases), [pragmas](https://sqlite.org/pragma.html), and selected
optional virtual tables. Overloads share a row. This does not enumerate every
syntax permutation, CLI extension, C API, or third-party module. The adapter's
public declarations and registrations must agree. Runtime function and pragma
lists check for omissions independently of the behavioral results.

A pass covers the displayed example on Linux. An unavailable optional feature
fails its attempted case. For example, CREATE VIRTUAL TABLE and MATCH use FTS5,
so their failures can reflect a missing module. The runner requires a probe for
every entry. Input hashes use paths relative to the SDK repository root.

Each process runs in its own database directory. The runner builds `extension.c`
in the parent temporary directory and attempts to load it through SQL with the
adapter's normal permissions. A denied load counts as a failure. Debug pragmas
must emit their expected diagnostics, since SQLite silently ignores unknown
pragmas. `shrink_memory` must reduce the connection's measured page cache and
preserve the stored blob length. `optimize` must produce index statistics.

## Linux build with extensions

Run these commands at the SDK root to measure the second Linux profile.

```sh
python3 -B modules/sqlite/build-linux.py
python3 -B tests/coverage/databases/sqlite/run.py --extensions
python3 -B scripts/site_databases.py
python3 -B scripts/test_coverage_catalog.py
```

The module checks the source and archive hashes before building SQLite into
`modules/sqlite/build/linux`. The runner checks which shared library the probe
loads. `extensions.json` contains the full standard inventory in the same order,
followed by `extensions.txt` queries for FTS, R-Tree and Geopoly. Compare the
shared entries directly. Adding both totals would double-count the base cases.
The function audit excludes native pointer exchange and Geopoly debug controls.
No test enables runtime loading of external SQL extensions.
