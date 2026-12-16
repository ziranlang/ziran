# Compiler cache retention

Ziran bounds disposable compiler caches under `$XDG_CACHE_HOME/ziran` (or
`$HOME/.cache/ziran`) to an 8 GiB high watermark and a 6 GiB low watermark.
The shared native C99 policy runs in the compiler and the existing archive
build helper. There is no service or timer. Ordinary scans run at most once
per five minutes; skipped scans retry on subsequent compiler/build completions.
The scan streams directories with bounded memory.
The budget counts allocated regular-file blocks in the recognized cache entries.

Only generated `artifacts`, `frontend`, `native`, and `objects` entries and
`projects/<sha256>/{compiler,zx2c,build,web-artifacts}` participate. These are
external cache paths, not a project's stable `build/` output. Package downloads,
sources, SDKs, histories, other cache folders and owner files are excluded.
Flat cache entries must have recognized compiler hash names and suffixes.
Symlinks, multiply linked files, foreign-owned or writable-by-others entries,
lock files and entries read or written during the last hour are preserved.
Eligible old files are removed in streaming directory order until the low
watermark is reached. Individual disposable cache files can be regenerated
independently; missing archive manifests or sidecar receipts force a rebuild.

Every compiler and archive build holds a shared lease inherited by descendants.
Cleanup needs a separate exclusive lease and cannot run while any such job is
active. Linux also defers for an older compiler using the same cache without
a lease, or when process inspection cannot establish its cache location.
Running applications, builds and tasks are never stopped. Protected
working sets can temporarily exceed the bound.

The cache filesystem also has a default 10 GiB free-space reserve, configurable
with `ZIRAN_CACHE_RESERVE_GIB` (an integer GiB value, `0` disables this pressure
threshold). Free-space pressure bypasses the scan interval and removes eligible
old files even below the size watermark. This policy only reclaims disposable
compiler caches; it cannot guarantee free space against unrelated writers.

`build/ziran-cache` requests an immediate eligible maintenance pass and reports whether it
scanned or deferred; with command arguments it
holds a lease while running that command. The normal compiler build creates
this small helper automatically. Focused isolated checks:

```sh
python3 tests/cache_retention.py
```
