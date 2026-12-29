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

The single-file frontend supports a subset of `package main`. Run the examples
under `src/compiler/frontends/go/tests/` with `./ziran run path/to/file.go`.
Only the reference checks and inventory refresh require the Go toolchain.

The suite groups the 166 productions into nine programs. It tests selected
uses of `fmt.Println`, integer constraints, pointers, closures, method
expressions, type switches and backward jumps. The channel example exercises
a queued sender, buffered integer messages and a receive with a default case.
It does not establish general scheduling, blocking or unbuffered rendezvous.
Numbers use ZX numeric values. Large integers, floating division, arbitrary
byte strings, slice sharing, map semantics, general interfaces and Go's
complete static type checks are outside the verified behavior. Other Go
packages and the full standard library are unsupported.
