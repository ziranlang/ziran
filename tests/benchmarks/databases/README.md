# Databases

These programs time the C interfaces of SQLite, PostgreSQL, MySQL, MariaDB and DuckDB: once as a native program and once as a packaged `.zx` app. Both use the same source and the same database library and take turns. The machine code of the app always comes from Clang, also on a computer where `ziran package` uses the graphics card. For MySQL and MariaDB, the native program uses MySQL's own client library and the app uses Ziran's client.

Each test adds up everything it reads. A different sum stops the run, so both sides do the same work.

```sh
python3 -B tests/benchmarks/databases/run.py                       # all databases
python3 -B tests/benchmarks/databases/run.py SQLite --pairs 9      # one database, more runs
```

The first run of each side only warms up and does not count. The table shows the median of the others. The servers are private ones on the same computer. Get them, and the libraries, as the tests of each module describe.

To measure on another computer, build the programs here and copy them together with this folder and the `build` and `tests` folders of the modules:

```sh
python3 -B tests/benchmarks/databases/run.py --pack folder
python3 -B tests/benchmarks/databases/run.py --packed folder --output results.json
```

`results.json` holds the last complete run, with the time of every single run, the commits and the computer. The tool writes this file. Never edit it by hand.

A ratio of 1 means that the app takes as long as the native program. Most of the time goes to the database itself, so a test that runs large queries stays near 1, and a test that reads one value at a time shows the cost of the calls.
