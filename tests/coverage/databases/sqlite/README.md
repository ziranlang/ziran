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
so their failures can reflect a missing module. Rows without a case remain
untested. Input hashes use paths relative to the SDK repository root.
