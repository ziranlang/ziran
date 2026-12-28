# TypeScript conformance checks

The inventory includes every entry in the pinned upstream conformance directory.
`conformance.py` verifies the archive digest from `../conformance/sources.json`.
It runs standalone `.ts` scripts regardless of size or compiler-option comments.
Declaration files, other source kinds, virtual projects, references, dependency
imports and suppression directives remain visible as untested. The filter is
conservative. After screening directives it ignores `//` comments on lines
with no earlier quote, backtick or slash. Mentions in other comments can still
exclude a file. Both compilers receive the original source.

For each selected script, `conformance.ts` compares acceptance or the first error
code with TypeScript 7.0.2. Both checkers see one file at a time with strict
checking, ESNext target and library, ES modules, bundler resolution and no
ambient packages. The profile stays fixed even when upstream comments specify
other targets or strictness. These checks do not run the upstream option matrix,
compare later diagnostics, verify emitted code or establish runtime API support.

A compiler crash, timeout, unexpected acceptance or different first error fails
the file. A broken reference project or inventory mismatch stops measurement.
The suite records the expected and observed outcomes for each checked file.

The TypeScript suite runs the emitted ESNext modules in the pinned Node with
`--js-decorators` so V8 parses class auto-accessors. The JavaScript library
and date comparisons keep their default Node options.

Document examples run the JavaScript emitted by the pinned checker in a fresh
Chromium iframe for each case. The only injected module supplies `print`, using
the same string conversion and line collection as the Node reference. The ZX
interpreter and native hosts use the HTML provider. The portable host runs the
compiled image with the browser document attached. All three outputs must agree
with the independent reference. These cases measure the tested DOM operations,
not layout, painting or visual equivalence.
