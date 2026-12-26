# TypeScript conformance checks

The inventory includes every entry in the pinned upstream conformance directory.
`conformance.py` uses the same archive digest and isolated script selection as
`../conformance/corpus.py`. Files outside that selection remain untested.

For each selected script, `conformance.ts` compares acceptance or the first error
code with TypeScript 7.0.2. Both checkers see one file at a time with strict
checking, ESNext target and library, ES modules, bundler resolution and no
ambient packages. The profile stays fixed even when upstream comments specify
other targets or strictness. These checks do not run the upstream option matrix,
compare later diagnostics, verify emitted code or establish runtime API support.

A compiler crash, timeout, unexpected acceptance or different first error fails
the file. A broken reference project or inventory mismatch stops measurement.
The suite records the expected and observed outcomes for each checked file.
