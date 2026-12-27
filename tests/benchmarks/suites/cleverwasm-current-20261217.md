# Current Linux cleverWASM comparison

The new capture on 17 December 2026 measured **76 of 162 inputs**. The geometric
mean of ZX01 time divided by cleverWASM time is **199.91×** for warm medians.
ZX01 won none of the 76 workloads. The other 86 inputs have no current paired
timings: 84 were not remeasured and two previously interrupted builds remain
unknown. Their saved arrays are empty.

| Current cohort           | Matched | Warm median ratio | Warm p95 ratio | ZX01 wins |
| ------------------------ | ------: | ----------------: | -------------: | --------: |
| Original fixed cohort    |      65 |           198.36× |        192.37× |         0 |
| Additional cohort        |      11 |           209.34× |        188.62× |         0 |
| Combined current capture |      76 |           199.91× |        191.82× |         0 |

Every ratio is ZX01 time / cleverWASM time; a larger value means longer ZX01
time. Each row's median uses 20 warm samples per engine. p95 is the nineteenth
ordered sample. Cohort ratios are geometric means of workload ratios. The
historical fixed-cohort ratio was 211.93×; it is not the current result. The
combined result uses all 76 newly measured rows, without mixing old timings.

## Scope and validation

This is Linux native execution on an AMD Ryzen 9 9950X, pinned to CPU 31. The
ZX01 path translates the exact pinned Wasm bytes through WABT 1.0.39 into the
existing C99 guest adapter, then packages a native AOT image. The stock
cleverWASM JIT executes the original Wasm. These are warm exported calls, not
application startup, graphical frame rate or a Shovey result.

All 162 identities and original Wasm hashes were checked. Each of the 76 guest
adapter hashes matched its prior source. Every newly packaged image passed its
expected i32 result in a separate execution profile before four alternating
pairs of fresh processes. Each process made three warmups and five timed calls.
The capture contains 1,824 warmups and 3,040 warm measured calls across both
engines. Every call's result was validated. Build, profile and startup costs do
not enter the warm-call ratio.

The separate profiles recorded **58,934,046 compiled entries, zero interpreted
entries and 1,852 entered compiled bodies summed across the 76 images**. The
fixed 65 account for 39,810,328 entries and 1,512 bodies; the additional 11 account
for 19,123,718 entries and 340 bodies. Counts cover guest and C99 adapter bodies,
exclude the host and count each entered body once per image. Fully compiled
execution does not imply native-Wasm-equivalent code or remove dynamic value,
memory and call costs. These counters do not attribute CPU time to those costs.

The recorded build phases sum to 6.692 seconds of translation, 2.151 seconds of
image compilation and 372.564 seconds of native packaging. Timed fresh-process
wall time sums to 185.470 seconds for ZX01 and 1.643 seconds for cleverWASM,
including warmups and process overhead. These totals exclude queue time and
separate profiles. The admitted capture ran from 01:00:24 to 01:10:39 UTC; peak
child RSS was 1,026,240 KiB. These observations are not a future-run ETA.

## Frozen inputs and evidence

The source base was [239e8c5436f9](https://git.waozi.xyz/ziran/ziran/commit/239e8c5436f927861f1693d4b583a6ce77e90c79)
with the contemporaneous Python adapter changes recorded as modified inputs.
The actual hashes, rather than a claim of a clean source commit, identify this
capture. All 580 scoped source inputs, copied SDK, compiler, runner, stock host,
harness and toolchain hashes stayed unchanged through the run.

| Input               | SHA-256                                                            |
| ------------------- | ------------------------------------------------------------------ |
| Compiler            | `a0d80bf47c99c003c03f06c427e333474917c018a73d07ccb1fc4d3190eed9cc` |
| Runner              | `e13b357682d7b8b9f34643ba80d2ade257249da2d6e7cca89d015e0b2fa5252d` |
| Source snapshot     | `87a67173193775fb72d980029305ee9a9e4abd503c29ddfc66356ea1c9e1eb10` |
| SDK manifest        | `1e49533612d5d66fcc0f42a6d0294cb08e8e2ce22a4949f97169b4d6f88552c0` |
| Stock clever host   | `5159e46db8436cac853f007eef64657d6b861190ba67fd2c7225f433ec24e60f` |
| Raw 76-case report  | `da7e75c529b3cd0e470966f2d64e08527410616138c2ee3b68e87a0f619107d3` |
| Raw fixed-65 report | `919592c4144ce5899340cfadddfe5d7bffaa734c91ca99fab6429e282a51d612` |

The exact [76-case report](cleverwasm-current-20261217.json),
[fixed-65 report](cleverwasm-current-20261217-fixed65.json),
[artifact audit](cleverwasm-current-20261217-audit.json) and
[capture receipt](cleverwasm-current-20261217-receipt.json) are retained.
The [site download](https://git.waozi.xyz/ziran/ziran/src/commit/60a006cee0c026edd68c35a23102de56bd8005c4/site/assets/cleverwasm-benchmarks-linux.json) adds
only cohort indices and links by hash to the raw capture; its timing rows are
identical. Raw artifacts and before/after manifests remain under
`/var/tmp/harmony/cleverwasm-current-20261217`.

The managed capture ID is `824401f51bbd7bf671f23d46086ddb133aea` (exit 0).
Private browser check `7435b156d5093776f0ee1e81384fec5cc7b1` (exit 0) verified
median/p95 calculations, all 12 groups, filters, three chart views, keyboard
selection, six light/dark layouts, suite switching and malformed-report rejection.
The independent retained-artifact audit is `c4ca90ee328e2b63a5df0de45eb000b2528d`
(exit 0). It rechecked all identities, images, AOT libraries, runner copies,
profiles, counters and samples. The earlier audit attempt used the wrong path
for core Wasm files; correcting the audit path required no capture changes.

Run the reusable [refresh driver](../cleverwasm/refresh.py)
through the managed command service, with the shared lock and a fresh directory:

```sh
env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
  HARMONY_DESKTOP_RECOVERY=0 MAKEFLAGS=-j1 JOBS=1 \
  flock /tmp/zx01-perf.aI5Mzl3l/bench.lock \
  python3 -B tests/benchmarks/cleverwasm/refresh.py \
  --inputs /home/wao/.cache/zx01-suites/cleverwasm \
  --work /absolute/new/output-directory --cpu 31 --memory-mib 4096
```
