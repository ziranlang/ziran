# Full Linux cleverWASM comparison

The archived ZX04 capture on 17 December 2026 attempted **all 162 inputs** and matched **152**.
The geometric mean of Ziran AOT time divided by cleverWASM JIT time is
**219.18×** for warm medians and **213.50×** for warm p95. The median workload
ratio is **234.76×**. Ziran won none of the 152 workloads.

| Cohort                | Matched | Warm median ratio | Warm p95 ratio | Ziran wins |
| --------------------- | ------: | ----------------: | -------------: | ---------: |
| Original fixed cohort |   65/65 |           171.13× |        169.67× |          0 |
| Additional cohort     |   11/11 |           188.99× |        184.92× |          0 |
| Remaining inputs      |   76/86 |           276.71× |        265.31× |          0 |
| All inputs            | 152/162 |           219.18× |        213.50× |          0 |

Every ratio is Ziran time / cleverWASM time; a larger value means longer Ziran
time. Each row's median uses 20 warm samples per engine; p95 is the nineteenth
ordered sample. Cohort ratios are geometric means of workload ratios. The
previous capture measured 76 inputs; its fixed-cohort ratio was 198.36×.

## Unpaired inputs

| Input                                   | Recorded reason                                                                                         |
| --------------------------------------- | ------------------------------------------------------------------------------------------------------- |
| calls/host-to-wasm                      | Host boundary requires an equivalent external call                                                      |
| calls/wasm-to-host                      | Host boundary requires an equivalent external call                                                      |
| compute/nalgebra-svd-solve              | Process exit -6 during validation                                                                       |
| crypto/zig-ed25519-verify               | Exceeded 15 s per process                                                                               |
| edge/minijinja-template-render          | AOT package failed; the 4 GiB memory monitor stopped the packaging toolchain at 10:42:19 UTC (4.07 GiB) |
| graphics/lyon-path-tessellate           | Process exit -6 during validation                                                                       |
| serialization/tinygo-json-twitter-parse | cleverWASM: incomplete native compilation in all four rounds                                            |
| text/sqlparser-query-ast                | AOT package failed; the 4 GiB memory monitor stopped the packaging toolchain at 11:24:30 UTC (4.28 GiB) |
| text/tinyexpr-formula-eval              | Process exit -6 during validation                                                                       |
| text/wasmparser-module-walk             | wasm2c failed                                                                                           |

## Concurrent load

The timing CPU was 31 throughout. The run was not exclusive. Rows do not record
separate start timestamps, so affected sets use conservative whole-attempt
bounds from the preceding workload's completion (or run start) to the row's
completion.

- **Studio build** (`scheduling.json`, overlap
  `37987c3d260b521c295515d5b1d76c667ed0`, CPU 0, 10:55:59–11:02:43 UTC, 404 s,
  exit 0): overlaps 24 workload attempts during the first run
  (`graphics/stb-dxt-compress` through `serialization/toml-manifest-parse`,
  indices 83–136, ending 10:56:00–11:04:27 UTC; 23 paired and unpaired
  `serialization/tinygo-json-twitter-parse`).
- **Breeze Android build** (`desktop_run bedc38081e21a1ae0d6b18b22fb794e5cc36`,
  CPU 0, `MemoryMax=4G`, 11:08:33–11:14:54 UTC, exit 143): overlaps the start
  of the remainder run (11:14:42 UTC) and one workload attempt
  (`serialization/yyjson-twitter-serialize`, index 140, ending 11:15:35 UTC).
- **Breeze Android build** (`desktop_run 0e3ccaea1ab165aab99d708b36ed4ed38a2b`,
  CPUs 0–3, `MemoryMax=8G`, 11:18:38–11:23:24 UTC, exit 0): overlaps five
  workload attempts during the remainder run (`text/md4c-markdown-html`,
  `text/nom-http-log-parser`, `text/pulldown-cmark-html`,
  `text/regex-lite-log-extract` and `text/similar-text-diff`, indices 151–155,
  ending 11:19:37–11:24:12 UTC).

All affected paired timings remain included in the reported totals and are
marked on the benchmark page.

## Scope and provenance

Linux native execution on an AMD Ryzen 9 9950X, pinned to CPU 31. Ziran
translates the pinned Wasm bytes through WABT 1.0.39 into the C99 guest adapter
and packages a native AOT image; cleverWASM
`cbfb4f91e87743de56dfb0b502912af7e0beee0c` executes the original Wasm. These
are warm exported calls, not application startup, frame rate or a Shovey
result.

The capture froze compiler `517cb8323c3b…` and runner `3d02603d2f20…` built
from `80fd13845d1d` with 16 uncommitted source changes, recorded in the
report's `ziran.source_changes`. The first run measured 147 inputs and stopped;
the remainder run measured the other 15 (indices 140, 143–147, 151–158 and 160) with the same frozen compiler, runner, harness, SDK and baseline.

| Record                  | SHA-256                                                            |
| ----------------------- | ------------------------------------------------------------------ |
| Composed full162 report | `a3334cfa234a283397b4253f46b4b0b609991f7c9e2269403274e7f73373efd2` |
| Fixed-cohort report     | `693e5ea36891e473eb0e8bf8d2a7933f59fb902b9f93f59c83a7696fafacc92b` |
| Expanded-cohort report  | `04913d592397db8f761393f8704970910bcdfa06d4b7342f0a11525fbe14046e` |
| Remainder receipt       | `8719f2c9d847a4e5b3e0c46621c9cbcfb2a638255bc6ac4106070d5ca8609376` |
| First-run revision      | `3d80f4b370311e68d35ea1c30fe6e4ec65b32f3fd2a9e19735bbdd92b64e00aa` |

The published `site/assets/cleverwasm-benchmarks-linux.json` is the composed
report plus `cohorts`, `capture` and `disclosures`; its `workloads` are
unchanged.
