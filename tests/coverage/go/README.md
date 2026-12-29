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
