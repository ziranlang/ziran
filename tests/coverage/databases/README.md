# Database coverage

Build SQLite with `python3 -B modules/sqlite/build-linux.py`, then run `python3 tests/coverage/databases/sqlite/run.py` for the SQL and extension checks. See [the SQLite test requirements](sqlite/README.md). Get DuckDB with `python3 -B modules/duckdb/build-linux.py`, get libpq and its test server with `python3 -B modules/libpq/build-linux.py --server`, and get the MariaDB and MySQL test servers with `python3 -B modules/mysql/tests/download.py`. Run `python3 -B tests/coverage/databases/calls.py` after the build inventory, then `python3 -B website/scripts/site_databases.py` to validate and render the saved results. SQLite has one report. It joins the SQL and extension checks with the functions of the C API, and each of them counts once. A C function passes there when it links and a test client calls it. The other databases have a report for the functions that link, and all recorded calls are in the report Database client calls.

`python3 tests/coverage/databases/inventory.py` refreshes the latter from pinned versions. It checks SHA-256 before extraction. The local SQLite header comes from the same SQLite 3.50.4 installation used by the probes. The other sources are upstream release files and, for MariaDB, two pages of its public documentation at one commit. Each distinct name counts once, including optional declarations. A listed function alone carries no passing credit.

| Inventory | What is counted |
| --- | --- |
| SQLite 3.50.4 | Functions declared with `SQLITE_API` in `sqlite3.h`, including the session extension |
| PostgreSQL 17.4 | Named exports with ordinals in `libpq/exports.txt` |
| MySQL 8.4.4 | Client, undocumented and nonblocking API functions in the libmysql CMake export lists. `MORE_HEADERS` names the headers beside `mysql.h` |
| MariaDB, December 2026 | Functions in the documentation of the C client, its binary log API and the nonblocking API that the MySQL list does not have |
| DuckDB 1.2.2 | `DUCKDB_C_API` function declarations in `duckdb.h` |

`NOT_APPLICABLE` in `inventory.py` names the functions that have nothing to run in the pinned Linux library or on ZX: other platforms, debug builds, proprietary parts, undocumented internals of a library and names without any effect. They stay in the inventory as untested, with the reason on the page, and never count as passed.

Run `python3 tests/coverage/databases/client.py` after updating an inventory or the SDK headers. `--check` compares a fresh run with the saved build results. The runner first verifies positive, undeclared-symbol and unresolved-link controls. If an SDK header is missing, every function that needs it fails the same prerequisite. Once the header compiles, the runner builds one ZX image per function address. This measures availability to C callers. It does not check signatures or execute database calls.

These inventories do not establish server, protocol, SQL dialect or binary compatibility. Ziran's SQLite checks run through its module on Linux. Using SQLite internally does not expose the SQLite C API to a ZX application.

## Run the clients together

Run `./ziran run tests/coverage/databases/example.c` at the SDK root. The example
encodes a binary payload with MySQL, decodes it with libpq, binds it to a SQLite
query and checks a DuckDB blob after SQLite closes. It needs no database server.
This integration check does not add extra hits to the individual API reports.

## Calls executed on ZX

The clients run with the module-built SQLite 3.50.4 on Linux. The runner checks
for column metadata and ordered update/delete support before recording calls.
These settings apply only to the client processes. The SQL checks use the same library.

Each test client is compiled to a saved ZX image, and the image runs with an
empty directory in `SQLITE_TEST_DIR`, `DUCKDB_TEST_DIR` and `PQ_TEST_DIR` for files. For the databases in
`NATIVE` of `calls.py`, the same source also runs as a native C program with the
pinned library, or for MariaDB and MySQL with a native build of Ziran's own client.
Both must print the same text, or the run stops. `ZX_ONLY` names the clients without a native run. Compare those with the scripts
in their modules.

The PostgreSQL clients use a private server that `modules/libpq/tests/server.py`
starts in a temporary folder, with a test certificate authority and a Kerberos
service. The MySQL clients use two private servers from
`modules/mysql/tests/server.py`, the MariaDB clients use one from `mariadb.py` in the
same folder, and `service.py` gives one client a private network with a DNS service. `modules/sqlite/tests/extension.py` builds native
extensions for the client that loads them, whose `ziran.toml` allows it. All servers stop when the run ends. Sockets need a
short path, so keep `TMPDIR` short.

The Database client calls report keeps one row for every function in all inventories. Each test client includes the SDK header before enabling call recording. A function-like macro marks each directly executed call and then invokes the actual function with its original arguments. A control checks that a call in a dead branch remains unrecorded. The runner rejects malformed traces, timeouts, failed assertions and nonzero exit codes. It writes a new snapshot only after every client succeeds. `python3 -B tests/coverage/databases/calls.py --check` repeats the executions and compares their results with the saved snapshot.

The snapshot fingerprints the runner, integration example, expected test clients,
C99 database include files, their quoted module headers and the Linux SQLite,
DuckDB, PostgreSQL, MariaDB and MySQL providers. The catalog rejects changed inputs or missing test clients. This check
does not fingerprint the whole toolchain or host libraries.

A call counts once per test program. Indirect calls and internal helpers earn no credit. The report marks unobserved functions untested, including functions which fail to link. A recorded call establishes execution on the tested inputs. It cannot establish exhaustive behavior, signature compatibility or server connectivity. The separate build reports show missing implementations. Run `python3 -B scripts/test_coverage_catalog.py` to check that every linked entry has at least one recorded call.


The DuckDB `result_errors.c` client exercises the portable result reader after a
rejected transfer, an interruption and destruction. Its calls count only as ZX
error and cleanup checks, and it has no native counterpart. Every function also
needs a successful call in another client. The other DuckDB programs open real
databases on ZX and natively and compare the text.
