# Portable compiler language measurements

Run from the SDK root on Linux with a current `build/ziran-compile`, `build/ziran-run` and `spec/zx-spec/build/zx01-check`. Use a new report path. The full command builds one complete portable compiler and each single-language selection serially. `--cold` requires `strace`.

```sh
b=tests/benchmarks/platform-runners/compiler-comparison
python3 -B "$b/modular.py" "$b/modular-results.json" --profile --cold
```

For a short check, use `--languages c99 --rounds 2`. Repeat `--languages` to compare additional sets in one report, for example `--languages c99,typescript --languages java`. The default is 11 timed rounds on the first CPU in the allowed affinity set. The report includes SDK and compiler revisions, tracked changes, tool and input hashes, load, raw samples and medians. It is written only after the input checks pass. Discard timing comparisons made under load.

- Selection uses the bootstrap source list and flags. The independent expectations in `tests/compiler/languages.py` constrain the actual frontend directories and required languages. Each omitted program must fail with the matching diagnostic and leave no output. Python participates in the portable matrix.
- Image sizes include the full wire Text and Functions tables (counts, headers and padding included). The size share divides selected bytes by complete bytes.
- Both guests use the same host, source, output path and cache. The selected guest goes first in odd rounds. Each image must equal the fresh native output byte for byte, including source lines. The independent reader verifies that output and the runner checks stdout. The time share divides the selected median wall time by the complete median. Only the build command is timed. Hello World exercises the print shortcut. `fixture.c` includes functions, structs and a loop. TypeScript consumes a C package image and, when C is included, its source.
- `--profile` alternates 11 pairs of native source and record builds per language. Outputs must be identical, and replay of a non-C program must parse zero C modules. The report retains the source profile and adds `replay` and the replay-to-source `library_ratio`. Library time sums non-overlapping self time attributed to other `.c` modules. It excludes unassigned time and shared phases without a C library path. The report includes the ratio of medians and every `c99.modules.parsed` count, including the entry when applicable.
- `--cold` measures the first workload separately in a new XDG cache for each guest. The trace spans driver exec to runner exit. Provider build time covers `compiler-cache.py --providers`, runner time begins at runner exec, and the rest belongs to the launcher, including provider discovery and pack restoration. Tracing adds overhead. This does not clear the OS file cache.

## Shared dependencies

```sh
python3 -B "$b/frontend_links.py"
python3 -B "$b/test_modular.py"
```

`npm run check` and the benchmark check `frontend-links.json` before building. `frontend_links.py --print` shows current counts for review. Reduce the affected entries when removing dependencies. Each file and reference has its own limit. The source scan counts direct frontend includes, package export identifiers, parser names, `python_module`, language suffix literals and language fields in `core/source.h`. It includes inactive preprocessor branches. It complements the compiler's archive checks and cannot establish binary isolation on its own.
