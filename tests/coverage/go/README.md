# Go grammar coverage

Run `python3 tests/coverage/go/refresh.py` with Go 1.27.4 on PATH to rebuild
all named EBNF productions from the toolchain's pinned `doc/go_spec.html`.
Run `node tests/coverage/run.ts go --output "$TMPDIR/go-results.json"`
from the SDK root. Add `--require-complete` to reject untested rules.

The reference compiler runs each Go program independently. Ziran compiles
the same source, then the ZX interpreter, portable JavaScript interpreter
and native executable must all match reference stdout. A production can
share an example with other productions. Every assigned example must pass.
This measures examples of grammar productions. It does not measure every
alternative, diagnostic, numeric edge case or standard library API.

## Scope

The frontend accepts one or more explicit `package main` files. See the
[multi-file example](../../../docs/cli.md#build-a-go-main-package). Run the examples
under `src/compiler/frontends/go/tests/` with `./ziran run path/to/file.go`.
Only the reference checks and inventory refresh require the Go toolchain.

The suite checks 166 productions with 184 rule examples across 12 programs. It tests selected
uses of `fmt.Println`, integer constraints, pointers, closures, method
expressions, type switches and backward jumps. The channel example exercises
a queued sender, buffered integer messages and a receive with a default case.
It does not establish general scheduling, blocking or unbuffered rendezvous.

Additional examples compare integer and floating division, multiple return
values, parallel assignment, slice sharing, capacity limits, overlapping
copies, zero values, map updates and comma-ok lookups. Collection tests use
scalar elements. Numbers use ZX numeric values. Large integers, arbitrary
byte strings, array value copies, general interfaces and complete static type
checking remain outside the verified behavior.

Selected `strings`, `strconv` and `math` operations are available alongside
`fmt.Println`. The compiler does not implement the full standard library.

Run `python3 src/compiler/frontends/go/tests/check.py` for additional comparisons
against Go, including multi-file packages in both input orders, alias scopes,
initialization order, duplicate source files and invalid package declarations.
These checks are separate from the grammar score.
