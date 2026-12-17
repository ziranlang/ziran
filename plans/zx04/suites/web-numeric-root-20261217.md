# Browser numeric graph roots, 2026-12-17

The numeric linker now accepts immutable `ARGUMENT`, supported typed integer
operations and direct calls. Joins retain a register's common physical local
while dropping differing constants and projections; retries collect all
incompatible registers together. Widened integer writes retain an exact word
projection. Projected double indices check the original value against storage
bounds before forming an address, so large or negative values cannot wrap into
valid indices. Fractional indices remain unsupported.

Capture-free closures may participate only as immutable callees inside a closed
graph. Internal storage returns carry a static identity, never an observable
root return. The initialized-module path is compiled from its actual branch;
an initializer's name alone never bypasses initialization. Guards pin the outer
storage object, own data property, typed buffer, length and function bindings.
Intrinsic accessors and copies avoid guest callbacks. Tagged arrays, aliases
across modules, captured closures and mutable locals remain unsupported.

Storage leaves without loops are excluded from scalar arithmetic root
candidates. They can still compile inside larger graphs. This moves the WASM-4
draw workload into one closed entry instead of copying module memory per pixel.
There are no benchmark-name exceptions or persistent dirty-memory assumptions.

## Verified scope

[Raw report](web-numeric-root-20261217.json), SHA-256
`96783be9fc412689f607b5e47943a97b017ff8d980bf38cb8df9f4ac74a3ed6a`.
Managed job `a46feef09534733b6066fab582eccca3d6a3` exited 0. All recorded
input hashes matched before and after.

The focused A/B uses the same fresh packed cartridge image in both arms,
current JavaScript compiler/runtime and the original versus changed numeric
linker. It is **not a new ZX versus stock WASM-4 score**. The stock report
supplies exact framebuffer checksums; no new stock timing is inferred from it.
Two pairs alternate fresh Chromium processes, with two warmups and five timed
96-draw batches per workload. Reset, checksum, compilation and counters stay
outside measured calls. Very short timings remain sensitive to timer resolution.

All nine workloads passed seven seeded checks in the diagnostic and every
timed arm: 315 framebuffer checks in total. The image contains 30 bodies, all
30 available as JavaScript compiled bodies. The candidate has nine available
numeric roots versus zero in the control. Actual diagnostic entries were
63 whole draws, 63 resets and 63 checksums: 189 attempts, 189 successes,
zero guard rejections and zero interpreted entries. Each draw had exactly one
numeric entry. Available root counts do not count internal Wasm graph calls or
executed JavaScript bodies.

| Workload | Control ms | Candidate ms | Candidate/control |
| --- | ---: | ---: | ---: |
| Horizontal lines | 0.1150 | 0.0150 | 0.1304 |
| Vertical lines | 0.1250 | 0.0550 | 0.4400 |
| Spokes | 0.2875 | 0.1050 | 0.3652 |
| Rectangles | 0.2325 | 0.0700 | 0.3011 |
| Ovals | 0.3175 | 0.0900 | 0.2835 |
| Monochrome sprites | 0.4300 | 0.1775 | 0.4128 |
| Four-color sprites | 0.4125 | 0.0800 | 0.1939 |
| Atlas regions | 0.1450 | 0.0275 | 0.1897 |
| Bitmap labels | 0.4950 | 0.1700 | 0.3434 |

Geometric mean candidate/control: **0.27611258418123785**. This bounded
diagnostic supports the whole-graph direction. It must not be multiplied into
an older ZX/stock result. A fresh full four-pair stock comparison remains due
after the shared compiler/runtime milestone is committed.

The second consumer, `tests/numeric/consumer.ts`, was freshly compiled by the
canonical compiler, job `bc97f6c8182db490f5c0fe5f6d94d3a5ac25`, exit 0.
Its five lines exactly match stock Node: `4294967295`, `1013904654.5`,
`1772486015.5`, `2913486502`, `2167297372`. Its three bodies are available as
JavaScript, with one linked root and five actual successful numeric entries,
zero rejections and zero interpreted entries. The focused unit suite also
passes typed arithmetic/comparison matrices and the storage/closure/join guards;
the web TypeScript project passes type checking.

Additional independent [semantic results](web-numeric-semantics-20261217.json)
compare the existing `tests/benchmarks/typed/edges.js` (155 lines) and
`tests/benchmarks/backends/fixture.ts` (seven lines) against stock Node in fresh
Chromium documents. Both outputs match exactly with zero interpreted entries.
These two guards use compiled JavaScript (26/26 and 7/7 available bodies),
with zero linked numeric roots; they do not increase the numeric execution
claim. Job `e0591091c395747f6779faa03749184ed5ba` exited 0 with stable
before/after source and compiler hashes. After the bounded timing window was
released, the canonical compiler advanced to
`ee52adf7a915ba36695e422e0a916a76541f1edee3a598ba75410e469b9d2701`;
that compiler built these two semantic images. The first semantic submission
(`a0e3cd7fab7b8e074f79996f9ace1dfd45ca`) rejected the changed compiler before
building anything. No old compiler was substituted.

## Input identities

The raw report includes every web source hash, reader/opcode hashes, package
lock, actual Chromium launcher/binary and before/after image/compiler hashes.

| Input | SHA-256 |
| --- | --- |
| Canonical compiler used to build the consumer | `e148d662ec285e2201eab102e8a3dda48e787f79b336f797f7dbfcdfe81475f3` |
| Packed WASM-4 ZX image | `50b2c9ff1bbafc452721ba6be3bac18cfbe0a4b5dd88c978dc8724112779eba0` |
| Second-consumer source | `85e32c79a587b92a497e61de56a9bf087c6086b651856895ee8d762b9a1009d2` |
| Second-consumer image | `fa9ab42ed52ae25f3a760ab7bab202b2487e1725fdada205f12dc1ae9ede2b73` |
| Candidate browser bundle | `4ee9e26191c125000add4700037a42af5c9f8eaa05ebb89b1d5f263af7a49b21` |
| Control browser bundle | `cdfe78429d24d64eeedd16059174e5d928f97e0e15af0acde7e7fda4740c1bdd` |
| Candidate numeric source | `2a076bb8a06191d178b2e021e3301f7a46058a9d8cb12e3912d8f4a95d90c595` |
| Original numeric source | `a667522eadc28798435aa702bc1da0173cf71df87f199bce9e939fe1e9ea1649` |
| Chromium 156.0.8078.114 binary | `de9abbeeac141325043fb2437cc84e109f9eb6398edcde92339930f2113e3713` |

Artifacts remain under `/var/tmp/harmony/numeric-linker-packed-20261217-2`;
consumer evidence is under `/var/tmp/harmony/numeric-consumer-20261217-1`.

An earlier tagged-array prototype passed checksums but regressed badly from
per-pixel descriptor checks and copies (geometric mean time ratio 384.59).
That implementation was removed. Its measured bundles/report are retained at
`/var/tmp/harmony/numeric-linker-probe-20261217-1`; they are rejected evidence,
not shipped performance. A later manifest submission selected a nonexistent,
unused Playwright cache browser and failed before launch (job
`0302dcd2b5273492f86a9518adcc172af23f`). The verified run hashes the actual
system Chromium used by the runner.
