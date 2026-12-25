# Full-application benchmarks

Real shipped applications measured end to end — startup, deterministic scripted
real gameplay, frame pacing, memory and package sizes — never synthetic
kernels. Each subfolder owns one application and compares its production build
across runtimes on the same source tree, assets and scenario.

## Contract (schema 1)

Reports carry `platform` (`id`/`os`/`arch`/`execution`), `application`,
`measured`, `host`, `participants` (`zx`/`love` labels plus status, revisions
and build records), `metrics` (`id`, `name`, `unit`, `lowerIsBetter`,
`zx`/`love` sample arrays and an optional `error` that suppresses comparison),
`scenarios` with explicit correctness conditions and per-run raw frame and
memory arrays and `artifacts` (sizes and sha256). Participant revisions and
input fingerprints identify the measured sources. Speed
comparisons are computed only when every measured run of a participant passes
validation; an unavailable or failed reference keeps its raw evidence with
`validation.referenceAvailable: false` and `comparisonComputed: false`.
`inputs.harness_snapshot` names the committed snapshot matching the executed
harness hashes, when available; publishing may enrich this after measurement.

## Run

```sh
TMPDIR=/mnt/storage/Projects/tmp \
  tests/benchmarks/applications/run --app shovey --platform linux
```

## Applications

- `shovey/` — Shovey: production ZX player versus stock LÖVE 11.5 (Linux
  first; other platforms are not measured yet).
- [Jungle Academy](jungle/) measures the ZX01 interpreter and native AOT with
  the same Linux package, bookshelf actions and saved progress checks, and the
  same scenes on a Moto e6 play through the device AOT package.
