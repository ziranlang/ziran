# Kotlin grammar coverage

Run `node tests/coverage/run.ts kotlin --output "$TMPDIR/kotlin.json"` from the SDK root.
`node tests/coverage/kotlin/oracle.ts` checks the reference programs independently.
The oracle uses Java and the Gradle module cache in `$GRADLE_USER_HOME` (default
`~/.gradle`). It requires Kotlin compiler-embeddable, stdlib, script-runtime and
reflect 2.2.0, the 2.2.0 scripting common, JVM, compiler-embeddable and
compiler-impl-embeddable artifacts, kotlinx-coroutines-core-jvm 1.8.0 and JetBrains annotations 13.0.
These dependencies are for the reference compiler only.

`python3 tests/coverage/kotlin/refresh.py` regenerates the inventory from the
pinned Kotlin specification parser grammar. All named parser rules count,
including untested ones. Lexer tokens, library APIs and Java interoperability
are outside this grammar score.

Each entry in `cases.ts` and `remaining.ts` lists the rules exercised by a program. The JVM adds
a unique package per program for batch compilation unless a package is already
present. The script runs directly via `-script`. The JVM checks the `actual`
function against a common `expect` declaration. ZX compiles the implementing
source only, so this checks the modifier syntax and function call, without
claiming multiplatform linkage. The same program body is
compiled to ZX and executed on the C interpreter, portable JavaScript interpreter
and native executable. Every assigned program must match JVM stdout on all
three executors to pass a rule. A single program may cover multiple rules.
This does not establish every grammar alternative, static type check or diagnostic.
