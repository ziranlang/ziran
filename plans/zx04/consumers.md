# ZX consumer inventory

**Retain ZX03 for the measured changes.** The shared expression, word-range,
view and Number optimizations all work after serialization. The JIT lab
also consumes the reopened graph. None introduces a new requirement for an
image producer or a guest. No production replacement for a reader, `zx2c`
or the x86-64 trace compiler has passed the platform gates. No removal is
scheduled. A future incompatible requirement needs a new format review.

## Which images were checked

The [image inventory](consumer-images.json) contains full SHA-256 digests
of the six inputs, inspector, web verifier and standalone C emitter. Four
inputs are all the `.zx` files returned by `git ls-files -- '*.zx'` in this
SDK checkout. The two fixtures came from the [retirement runs](retirement-samples.json).
The source paths for the web builds come from the [build instructions](../../site-kryon/README.md#live-apps).
An external source path alone does not establish that an exact rebuild is possible.

| Input | Image SHA-256 prefix | Modules | Functions | Source and lock status |
| --- | --- | ---: | ---: | --- |
| Explorer | `b6452198b45d` | 42 | 753 | External Explorer project, revision and lock unverified |
| Kanban | `746b6f1a1016` | 44 | 721 | External Kanban project, revision and lock unverified |
| Terminal | `58d18abe9e03` | 13 | 483 | SDK `examples/frameworks/xterm.tsx`, no example lock captured |
| Workbook | `0a1ea2ba7f56` | 62 | 980 | External Workbook build script, revision and lock unverified |
| Numeric | `cc96771d4d5b` | 1 | 7 | SDK `fixture.ts`, no imported module |
| Effects | `9973b23b9029` | 3 | 19 | SDK `effects.ts` and relative `bytes` import, no independent app lock |

For each image, compare `ziran-compile inspect - --details` with `decode` in
`src/zx/format.ts` using `build/zx-reader.wasm` under Node. Check the native
image digest against the input, then compare module identities in order,
function counts, service names, root, entry and view IDs. All six agreed.
The two hosts share the C graph verifier. This tests integration and decoding,
with separate header handling on the web. It cannot detect a verifier defect
shared by both builds.

Both hosts rejected all 24 modified inputs before execution. Each image was
cut to 12 bytes, given version 4, given a nonzero reserved word, and shortened
by one byte with its total length adjusted. These checks leave internal type,
control-flow and provider rejection tests open. No existing guest was launched
or rewritten during this inspection.

For both fixtures, compare `build/zx2c IMAGE` with
`build/ziran-compile emit-native IMAGE` and repeat with `--functions-only`.
All four pairs emitted byte-identical C. Both commands also reproduced each
digest from standard input. Both call `zx2c_write`. This shows
agreement between command interfaces and gives no reason to remove the
standalone CLI. The SDK's packaged C results are recorded separately.

## Rebuilds and cached code

On Linux, a new `build` and a separate `encode` reproduced the saved bytes
of each fixture. Both packaged programs printed the expected results. Using
an empty private `XDG_CACHE_HOME`, each image generated a distinct AOT cache
key. A warm build returned the same library digest and left the cached inode
and modification time unchanged. Package and cache copies had distinct inodes.

Two independent changes to the disposable cache tested integrity. Truncating
the cached library and removing its checksum receipt each caused a rebuild
with the original digest. Each original package copy still ran. For each
image, a launch configuration naming the other image's library was rejected
by the binder. Naming a missing library also failed. All four launches exited
with status 1 and no guest output. Rebuilding during packaging and refusing a
broken package at launch are separate behaviors.

## Replacement gates

Each row retains the current implementation. A blank image means this check
has no measured artifact for the consumer. No replacement revision is assigned
until the specific row has a proven substitute. The [guest digest](portable-guest.md#reproduction-data)
identifies a temporary test app whose source and lock were not retained.

| Consumer | Verified image or input | Evidence and remaining requirement |
| --- | --- | --- |
| Compiler CLI | Numeric, Effects | Rebuild and encode agreed. Extend the [harness](../../tests/benchmarks/backends/run.py) checks to other frontends. |
| Inspector | All six | Native and web metadata agree. Preserve offsets, diagnostics and graph output. |
| Standalone `zx2c` | Numeric, Effects | Full and functions-only output match the driver. Standard input passed. Check cross-compilation and the Windows CLI. |
| Package builder | Numeric, Effects | Packaged Linux runner and direct controls agree on output. Verify provider ABI, stale bindings and cache invalidation on every packaging target. |
| Linux `ziran-run` | Numeric, Effects, [Shovey](shovey.md) `8a44dce5a7bf` | Both fixtures agree across portable and packaged runs. The compiled game passed one seven-pair [Shovey gate](../zx03/acceptance.md#linux-shovey-performance-contract). Repeatability and core execution remain open. |
| POSIX `zx-core` | | Exercise console, exported calls and errors with no display dependencies. |
| Portable `libzx.a` | | Check embedding, disposal, cancellation, callbacks and per-host capabilities. |
| Embedded guest provider | `6c3337f6aab6` | [Pinned opens](portable-guest.md) passed on Linux and Android. Verify real publisher identity, offline staging, revocation and shutdown. |
| Android standalone player | | Check the document picker, console, Canvas, rotation and low memory on ARM64. |
| Inner Breeze | | Verify first presented frame and acknowledged input on the downloaded guest, including interrupted updates and cold restart. |
| Windows x64 player and tools | | Keep the existing MinGW targets. Verify installed execution, imports and packaging on Windows. |
| Web player | All six | Decoding passed. Exercise browser startup, Wasm providers, permissions and actual user interactions. |
| Module registry | | Record resolved versions and lock digests, verify installation and initialization order, and compare exported signatures. |
| Update flow | | Preserve IDs and saves across an upgrade. Reject incomplete or incompatible image, manifest and provider sets. |
| Examples | Terminal | Inspect the SDK examples with locks under `examples/` and verify each actual host. |
| Cached AOT artifacts | | Cold, warm and damaged cache cases passed. Check mismatched headers, profiles, flags and interrupted publication in `src/compiler/aot_cache.h`. |
| Runtime traces | | Before retiring `src/zx/trace_x64.h`, cover loop exit state, carried values, guard misses, code size and latency on both numeric and Lua consumers. |

The single-threaded [retirement experiment](reentry.md#retiring-a-live-entry)
reclaims one compiled visitor. It does not replace the production loop emitter
or cover suspended contexts. Keep the [shared optimizer](first-pass.md),
portable execution and matching host services available in each release.
