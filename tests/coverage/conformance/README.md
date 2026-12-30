# Independent conformance tests

Run from the repository root after installing the pinned npm dependencies. The runner uses Node.js with TypeScript support, Python 3.11 or newer, curl, Make, a C compiler and Clang for LLVM IR. For images with page bindings it uses the HTML provider and headless Chromium through Playwright. It needs no display. The runner uses `npm exec` to fetch and cache the exact Test262 Node and Bun versions in `sources.json`. This leaves the project’s default Node version unchanged. It builds the current checkout, then measures the backends sequentially.

```sh
npm run coverage:conformance -- --output /tmp/conformance.json
npm run coverage:conformance -- --seed 12345 --limit 50 --iterations 64 --require-complete
npm run coverage:conformance -- --all --output /tmp/all-eligible.json
```

The default run selects 256 files from each language profile and 128 generated programs with seed 262. Eligible paths are ordered by SHA-256 of the decimal seed, a colon and the path. `--all` selects every eligible file. It does not expand the adapters to cover an entire upstream suite. Each generated case uses a separate stream derived from the seed and index. The report includes the exact generated programs. To replay a failure use the same seed and at least the original limit and iteration count.

The normal command reports mismatches and exits successfully after a completed measurement. `--require-complete` also fails on any mismatch or unresolved reference in the selected set. A missing dependency, invalid digest, broken reference checker or change to measured inputs aborts publication. Reports include the checkout base, the number of modified input paths, and a fingerprint of the private copies of the measured binaries, runtime object, portable bundle and adapters. The base alone cannot reconstruct a dirty build.

## What a pass measures

- **Test262** scans JavaScript files under `test/`. Tests whose code names `eval`, `Function`, `this` or `globalThis` run as real scripts in the reference engines and through `runScript` in Ziran, so their variables belong to the global object. The other tests run in a function. The strict function adapter takes positive `language` and `built-ins` cases that call `assert`, `assert.sameValue`, `assert.notSameValue`, `assert.throws` or `assert.compareArray`. It also checks property descriptors with `verifyProperty`, `verifyCallableProperty` and `verifyAccessorProperty`. The two sides load the requested `propertyHelper.js`, `testTypedArray.js`, `compareArray.js` and `isConstructor.js` files in declaration order from the pinned archive. Fixtures, custom flags, other includes, unsupported assertion APIs and script globals remain excluded. The pinned Test262 Node engine runs `sta.js` and `assert.js` in a fresh realm. `$262.createRealm()` creates another VM context with distinct globals and constructors in the reference engine. The Ziran adapter exposes the same host operation through `createRealm`. ZX and native allocate independent globals, constructors and prototypes on the same heap. The portable interpreter creates a VM context and installs its own regular expression escape implementation there. Well-known symbols are shared across realms. This profile does not exercise arbitrary script evaluation in a child realm. The `RegExp/escape/cross-realm.js` case checks the escape function on the other realm’s `RegExp` constructor. For cases declaring `Math.sumPrecise` or `iterator-chunking`, the reference realm loads the pinned core-js implementations of `Math.sumPrecise` and `Iterator.prototype.chunks` before running the test. Those results carry `reference: "core-js"` in the report. These implementations never run inside Ziran. V8 judges every file first. Where it lacks a proposal or fails the file’s own assertions, the same worker runs on JavaScriptCore in the pinned Bun, and after that `engine262.ts` runs the file on the pinned engine262 interpreter. Those results carry `reference: "jsc"` or `reference: "engine262"`. A file no engine completes is unresolved. For files using only `assert.sameValue` with no includes, Ziran checks SameValue directly in `main`. For the other supported calls, both sides use the pinned `sta.js` and `assert.js` harness with a counter at each successful assertion return. A pass requires that ZX, the native executable and the portable interpreter all complete with the reference’s assertion count, which is zero for a file that completes without reaching an assertion. For synchronous Test262 scripts the portable worker follows the reference host after successful entry completion. A later unhandled promise rejection does not change the synchronous assertion result. Startup errors, missing counts, mismatches and timeouts still fail. Other programs retain normal host rejection handling. Unsupported syntax and compiler rejections are failures. The runner compiles these Test262 bodies as `.js` sources with an explicit strict directive in the function containing the test, preserving the reference’s Script grammar. Fixed interactions and generated programs retain their `.mjs` Module goal. All use Ziran’s parser, lexical binding and ZX lowering. The TypeScript profiles compile `.ts` sources with strict checking.
- **Microsoft TypeScript** scans `.ts` files in `tests/cases/conformance/`. The adapter excludes declaration files, external dependencies, suppression directives and harness options other than `target` and `strict`. It rechecks each file separately with the project’s pinned checker in strict ESNext mode, overriding the upstream settings. It compares acceptance or the first TypeScript error code. It does not check diagnostic positions, secondary errors, declaration output or the original baseline matrix. Both language profiles exclude non-UTF-8 input and files over 16 KiB.
- **Web Platform Tests** uses every entry of the pinned named-character-reference data file. The production HTML parser decodes each entry as a paragraph fragment and the probe collects the resulting text. The CSS probe checks validity for all rows of seven valid and invalid RGB, HSL, HWB and invalid hex fixtures. Numeric RGB and RGBA expectations also check each channel within one step on the 0–255 scale. These are parser adaptations with no browser layout or serialization measurement.
- **Generated programs** vary numeric expressions, shifts, BigInt, array operations, closures, nullish values and Unicode. **Fixed interactions** test specific boundaries including negative zero, sparse arrays, iterator cleanup, exception types and short-circuiting. Each body runs in Node and all three Ziran targets. All outputs must agree. **Invalid TypeScript** checks selected bad programs with both checkers and requires the same first error code.

Each result belongs to one profile. Do not add these counts to the feature inventory or interpret a sample as a project-wide pass rate. For the site, run `python3 scripts/site_conformance.py /tmp/conformance.json`, format `site/coverage/conformance.html`, then run `python3 scripts/site_assets.py` and `python3 scripts/site_links.py`.

## Test262 with its own harness

The strict profile above excludes tests requesting other harness files, modules or expected errors. `test262.py` also runs those cases.

```sh
python3 tests/coverage/conformance/test262.py -n 8 -o /tmp/test262.json
python3 tests/coverage/conformance/test262.py test/built-ins/Promise
```

[test262-failures.txt](test262-failures.txt) lists the files that fail, so a run only tells what changed and ends with an error when a file is new there. `--record` writes the changes into the list. `-n 8 --part 0` to `--part 7` are the whole suite in eight parts of about six minutes.

On 23 December 2026, 44,715 of the 47,850 files that ran passed (93.4 %). These 6,443 of the 54,293 files didn't run and are in neither number: the folders intl402 (3,421), staging (1,487) and annexB (1,086), helper files of other tests (294), the folder harness (117), raw scripts (29), and files that need a host Ziran isn't (9). Of the 3,135 failures, 1,355 are left out on purpose:

- 579 need sloppy mode and 311 need `with`. Modules and TypeScript are always strict, and Ziran compiles every program that way.
- 465 need direct `eval`, which would put the compiler into every app.

They stay in the list as failures. The other 1,780 are gaps to close.

`-n 8` takes every eighth file, chosen by the hash of its name. Each test runs once in the interpreter, as the body of a function, so a test about global variables of a script can fail for that reason alone. The assertions are Test262's own and no reference engine runs. A test that must be rejected passes when the compiler rejects it; which error it gives is not compared. The summary counts every file left out: `intl402`, `annexB`, `staging`, raw scripts, and tests that need a host with features such as `IsHTMLDDA`.

## Upstream data

`sources.json` records the revisions and SHA-256 digests. Downloaded archives are streamed as test data without extracting repository trees. The cache uses `$XDG_CACHE_HOME/ziran/conformance` or `~/.cache/ziran/conformance`. A corrupted cache entry fails verification. Remove that entry and fetch it again. Review new pins and profile changes before running them. The execution timeouts are operational limits, not a sandbox for untrusted programs.

The fixtures remain with their upstream projects. See the licenses for [Test262](https://github.com/tc39/test262/blob/e4a5a93b463b02653ce963c58c9fabbfaec528d3/LICENSE), [Microsoft TypeScript](https://github.com/microsoft/TypeScript/blob/1e4744d68260a7cb91b62b12edc3f6a2187faaf1/LICENSE.txt) and [Web Platform Tests](https://github.com/web-platform-tests/wpt/blob/3d7a5a5ccb0373abe7072dab20be08072ac99753/LICENSE.md).

The JavaScript inventory suite (`npm run coverage:javascript`) shares `adapter.ts`, `execute.ts` and the upstream pins. Its broader profile also runs helpers, async scripts and syntax rejection checks. See [the inventory workflow](../README.md#javascript--test262) for denominators and saved site updates.

Runtime suites report `execution` for ZX, portable and native. Each backend shares the suite's total corpus, exclusions, eligible and selected counts. `attempted` counts runner calls, including failed calls. `notRun` counts selected cases blocked before that call by `compiler` or `nativeBuild` failures. A completed run without a reference is unresolved and receives no passing credit. A runner error remains visible even if the overall case is unresolved. These counts describe behavior and do not certify runtime language independence.

## Published denominators

The reports retain every pinned Test262 and TypeScript conformance file, including files outside the adapter. Regenerate the complete WPT HTML and CSS directory counts with `python3 tests/coverage/conformance/wpt_files.py`. The manifest hashes the sorted Git blob IDs and paths at the pinned revision. The file counts include support files. The individual reference and color probes count separately. Passing one of those probes gives no credit for executing an upstream browser test file.
