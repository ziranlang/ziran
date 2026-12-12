# Independent conformance tests

Run from the repository root after installing the pinned npm dependencies. The runner uses Node.js with TypeScript support, Python 3.11 or newer, curl, make and a native C compiler. It needs no display. It builds the current checkout, then measures the backends sequentially.

```sh
npm run coverage:conformance -- --output /tmp/conformance.json
npm run coverage:conformance -- --seed 12345 --limit 50 --iterations 64 --require-complete
npm run coverage:conformance -- --all --output /tmp/all-eligible.json
```

The default run selects 256 files from each language profile and 128 generated programs with seed 262. Eligible paths are ordered by SHA-256 of the decimal seed, a colon and the path. `--all` selects every eligible file. It does not expand the adapters to cover an entire upstream suite. Each generated case uses a separate stream derived from the seed and index. The report includes the exact generated programs. To replay a failure use the same seed and at least the original limit and iteration count.

The normal command reports mismatches and exits successfully after a completed measurement. `--require-complete` also fails on any mismatch or unresolved reference in the selected set. A missing dependency, invalid digest, broken reference checker or change to measured inputs aborts publication. Reports include the checkout base, the number of modified input paths, and a fingerprint of the private copies of the measured binaries, runtime object, portable bundle and adapters. The base alone cannot reconstruct a dirty build.

## What a pass measures

- **Test262** scans JavaScript files under `test/`. The strict function adapter takes positive `language` and `built-ins` cases that use `assert.sameValue`. It conservatively excludes fixtures, custom flags and includes, other assertions, and references to script globals or harness helpers. Node runs the pinned `sta.js` and `assert.js` in a fresh realm. A failed reference run, missing API or zero completed assertions is unresolved. Ziran runs the same body in `main` with a SameValue check and a counter. A pass requires that ZX, the native executable and the portable interpreter all complete with the same assertion count. Unsupported syntax and compiler rejections are failures. This measures adapted programs, including restrictions of the TypeScript frontend.
- **Microsoft TypeScript** scans `.ts` files in `tests/cases/conformance/`. The adapter excludes declaration files, external dependencies, suppression directives and harness options other than `target` and `strict`. It rechecks each file separately with the project’s pinned checker in strict ESNext mode, overriding the upstream settings. It compares acceptance or the first TypeScript error code. It does not check diagnostic positions, secondary errors, declaration output or the original baseline matrix. Both language profiles exclude non-UTF-8 input and files over 16 KiB.
- **Web Platform Tests** uses every entry of the pinned named-character-reference data file. The production HTML parser decodes each entry as a paragraph fragment and the probe collects the resulting text. The CSS probe checks validity for all rows of seven valid and invalid RGB, HSL, HWB and invalid hex fixtures. Numeric RGB and RGBA expectations also check each channel within one step on the 0–255 scale. These are parser adaptations with no browser layout or serialization measurement.
- **Generated programs** vary numeric expressions, shifts, BigInt, array operations, closures, nullish values and Unicode. **Fixed interactions** test specific boundaries including negative zero, sparse arrays, iterator cleanup, exception types and short-circuiting. Each body runs in Node and all three Ziran targets. All outputs must agree. **Invalid TypeScript** checks selected bad programs with both checkers and requires the same first error code.

Each result belongs to one profile. Do not add these counts to the feature inventory or interpret a sample as a project-wide pass rate. For the site, run `python3 scripts/site_conformance.py /tmp/conformance.json`, format `site/coverage.html`, then run `python3 scripts/site_assets.py` and `python3 scripts/site_links.py`.

## Upstream data

`sources.json` records the revisions and SHA-256 digests. Downloaded archives are streamed as test data without extracting repository trees. The cache uses `$XDG_CACHE_HOME/ziran/conformance` or `~/.cache/ziran/conformance`. A corrupted cache entry fails verification. Remove that entry and fetch it again. Review new pins and profile changes before running them. The execution timeouts are operational limits, not a sandbox for untrusted programs.

The fixtures remain with their upstream projects. See the licenses for [Test262](https://github.com/tc39/test262/blob/e4a5a93b463b02653ce963c58c9fabbfaec528d3/LICENSE), [Microsoft TypeScript](https://github.com/microsoft/TypeScript/blob/1e4744d68260a7cb91b62b12edc3f6a2187faaf1/LICENSE.txt) and [Web Platform Tests](https://github.com/web-platform-tests/wpt/blob/3d7a5a5ccb0373abe7072dab20be08072ac99753/LICENSE.md).
