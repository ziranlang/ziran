# TypeScript conformance checks

The inventory includes every entry in the pinned upstream conformance directory.
`conformance.py` verifies the archive digest from `../conformance/sources.json`.
Standalone `.ts` scripts reuse one project with a fresh snapshot for each file.
Source-only fixtures with imports, suppression directives or `@filename` sections
run in separate directories. Each section keeps its relative path, with a leading
slash or `./` rooted in the fixture. The `.mts` and `.cts` extensions stay intact.
Projects requiring references, links, configuration
files, other extensions or ambiguous paths remain visible as untested.

`conformance.ts` compares acceptance or the first error code for every root with
TypeScript 7.0.2. The reference checks the roots together. Ziran checks each root
as an entry point with its sibling files present. A fixture passes only if every
root agrees. An error in a dependency cannot match an error on the entry point.
The reference uses strict checking, ESNext target and library, ES modules,
bundler resolution and no ambient packages. For source projects it checks `.js`
and `.d.ts` files and preserves JSX in `.tsx` files. The profile stays fixed even
when upstream comments specify other targets or strictness. These checks do not
run the upstream option matrix, compare later diagnostics, verify emitted code or
establish runtime API support.

A compiler crash, timeout, unexpected acceptance or different first error fails
the file. A broken reference project or inventory mismatch stops measurement.
The suite records the expected and observed outcomes for each checked file.

To repeat a comparison, pass the report ID directly to the runner.

```sh
node tests/coverage/run.ts typescript --only conformance/ambient/ambientDeclarationsPatterns_merging1.ts
```

End a selection with `/` to run a directory and its descendants. Use
`--only conformance/jsx/` for JSX, or `--only conformance/` for the full set
of runnable upstream files. Overlapping selections run each project once.
Every requested directory must contain at least one runnable file.

A comma-separated list can mix upstream files with API and diagnostic IDs.
Each selected project keeps all its files. The runner verifies the archive and
inventory before filtering and rejects unknown or excluded files. Filtered runs
cannot be published as full coverage.

A selection containing only declarations, diagnostics or upstream projects builds
just the compiler. It still verifies the driver files, SDK imports, prepared cases
and reference results. Adding an executable case also builds the runtime and web
providers.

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

Both language suites register the API examples in `../javascript/registrations.ts`.
The TypeScript frontend compiles the original `.ts` programs. The JavaScript
frontend compiles the pinned checker's emitted modules. Each suite keeps its
own example when both define the same case ID for the same feature. A passing
result in either suite supplies no evidence for the other.

The reference checker sees case-only filename pairs such as `Window` and
`window` in separate projects. Both keep their exact case IDs in the output.
Chromium runs bounded batches, still creating a fresh iframe for each example.

Both suites run ordinary browser cases, including ASTC, separately from the
Vulkan profile used for WebGPU and normalized 16-bit textures. The GPU reference
checks the adapter before evaluating WebGPU cases. A missing required texture
extension counts as a reference failure. `ZIRAN_COVERAGE_GPU=hardware` requests
a hardware adapter and `ZIRAN_COVERAGE_GPU=cpu` requests the software profile.

For a focused check, pass exact comma-separated fixture IDs, for example
`node tests/coverage/run.ts typescript --only mapped-generic-return,run-console.assert --output /tmp/ts-focus.json`.
Omit `--only` to run all cases including the full console and upstream suites.
