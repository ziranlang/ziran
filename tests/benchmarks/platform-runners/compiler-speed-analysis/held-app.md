# Held-type app diagnostic window

Preparation only. No app data has been captured with this driver. The read-only
preflight counted 3,651 Breeze paths and 2,130 Practice paths, then rejected a
stale `src/zx/protect.c` dependency in the shared compiler archive. The archive
recorded `4a0e92abd807…` and the checkout had `9c318832f5f3…`. Reconcile the
production build and review a matching [fixture receipt](held-diagnostic-results.json)
after the runtime hold clears. The fixture checks only the checker dependencies.
The app gate checks the entire archive.

## Review and operation

Run from the Ziran root with `d=tests/benchmarks/platform-runners/compiler-speed-analysis`.
`python3 "$d/held-app-test.py"` exercises the parser, rejection cases, bounded
child supervision, identity comparisons and duplicate journal protection.
`python3 "$d/held-app.py" preflight` reads current inputs without invoking the compiler.

After explicit release, use one new journal directly under this benchmark for
the entire window. Invoke `python3 "$d/held-app.py" PHASE "$d/JOURNAL"` separately
for each phase. Never reuse an interrupted reservation or start another window
to retry a failed capture. Check receipts and coordinate recovery first.

1. `control` validates production and records the reviewed diff. It performs one
   direct build each for Breeze and Practice, in that order, with image inspection.
2. `apply` requires both successful controls, identical inputs and the reviewed
   preimage. It applies only the generated header diff. Run the normal serial
   `make -j1 build/ziran-compile` separately and check its exit status.
3. `metered` requires the matching patched header, a changed binary, manifest
   and archive, and matching remaining inputs. It performs one build per app
   and compares inspected image length and SHA-256 against its control.
4. `restore` reverses only the recorded patch against the exact metered header.
   Do this even after a failed build or capture. If the header changed or the
   apply receipt is missing, inspect the interruption before touching the file.
   Never reset the checkout. Run `make -j1 build/ziran-compile` separately again.
5. `verify` requires the original production identities, including the executable,
   archive and manifest. Then run `python3 "$d/held-diagnostic-test.py" --check-preimage`
   and `python3 src/compiler/frontends/typescript/tests/sdk/held_results.py` for focused production verification.
   Report any mismatch and preserve the journal, including unsuccessful phases.

The driver never runs Make. Each phase holds a nonblocking lock on its journal
only. Start records precede side effects. Each JSON file is flushed and published
with an exclusive hard link. A failed phase retains completed metrics and exits
nonzero. A start without a terminal record means the outcome is uncertain.

## Evidence and limits

The compiler gate hashes archive dependencies, configuration, compiler tool,
compiler Make inputs from its embedded input list, five frontend archives and
active `*-headers.d` files with their prerequisites. It also records the source
revision, diagnostic tools, patch and header hashes. These checks cannot prove
which source bytes produced an arbitrary existing executable.

Both arms use fresh private XDG and temporary directories per app, serial settings,
C99 cache disabled and no profiling. The direct `install` step precedes the build.
Only shared `zx-reference-*.inc` inputs are explicitly linked into the private
cache. Their hashes must match. Source inventories cover tracked and nonignored
untracked source and configuration extensions in each app and the repositories
listed by lockfile sources and local links. They include the local override file
and locked package files and assets. Inventories are checked before install, after
install and after inspection. This is a conservative inventory. It can detect
unrelated edits and miss transient changes, ignored or generated files, external
includes, dynamic reads and assets outside the enumerated paths. It is not a
trace of actual reads or proof of complete transitive identity.

Every child has a timeout and a 192 KiB stderr limit. Only counts, hashes, exit
status, fixed failure categories and validated aggregate diagnostic data survive. The first overflowing
read can add up to 8 KiB before termination. Process CPU and peak RSS from Linux
`wait4` are diagnostic and reported separately for install, build and inspection.
See [round definitions](held-diagnostic.md) for instrumentation overhead and the
limits of the conservative dormant count. No score or speedup follows from it.
