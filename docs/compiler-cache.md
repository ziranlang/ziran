# Compiler cache retention

Ziran bounds disposable compiler caches under `$XDG_CACHE_HOME/ziran` (or
`$HOME/.cache/ziran`) to an 8 GiB high watermark and a 6 GiB low watermark.
The shared native C99 policy runs in the compiler and the existing archive
build helper. There is no service or timer. Ordinary scans run at most once
per five minutes; skipped scans retry on subsequent compiler/build completions.
The scan streams directories with bounded memory.
The budget counts allocated regular-file blocks in the recognized cache entries.

The budget covers `artifacts`, `frontend`, `native` and `objects`, plus
`compiler`, `build` and `web-artifacts` under `projects/<sha256>/`.
Cleanup also recognizes legacy `zx2c` directories. Project outputs, package
downloads, sources, SDKs and histories stay outside this budget.
Flat cache entries must have recognized compiler hash names and suffixes.
Symlinks, multiply linked files, foreign-owned or writable-by-others entries,
lock files and entries read or written during the last hour are preserved.
Eligible old files are removed in streaming directory order until the low
watermark is reached. Individual disposable cache files can be regenerated
independently; missing archive manifests or sidecar receipts force a rebuild.

Every compiler and archive build holds a shared lease inherited by descendants.
Some job nearly always holds it, so most of the cache is trimmed without waiting:

- Native objects (`native`, `native/llvm`, `android`) have a lock of their own, and
  a build reads an object completely before it uses it. Cleanup takes that lock and
  removes an object that nobody read for two hours. The file system's access time
  proves it: when an object was read since its last change, cleanup only renews the
  change time, so that the next read is recorded again also with `relatime`.
- LLVM's link cache (`thinlto-*`) allows removal at any time.

Everything else needs a separate exclusive lease and stays while any job is active, as
do objects on a file system without access times and on systems other than Linux.
Linux also defers these for an older compiler using the same cache without
a lease, or when process inspection cannot establish its cache location.
An entry that must stay never keeps cleanup from the next one.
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

## Native builds on Windows

A build that runs on Windows keeps the objects of its C sources without Python, in
`%LOCALAPPDATA%\ziran\projects\<sha256>\compiler\native`
(`src/compiler/driver/windows_objects.c`). It follows the rules of
`tools/compiler-cache.py`: the key covers the compiler's own programs, the flags and
the text of every file GCC read, each object has a checksum, and new files are renamed
into place under a lock.

Two things differ, because starting a program is slow on Windows. Linux preprocesses
every source on every build. Windows keeps the list of headers that GCC wrote, and also
each place where GCC looked for a header and found none, so that a new header in such a
place compiles the source again. Sources with `__DATE__`, `__TIME__` or `__TIMESTAMP__`
aren't kept. And the limit is 1 GiB: a build that compiled something and finds more
removes the objects used least lately down to 768 MiB, but none from the last hour.

One processor stays free, and each running GCC gets 512 MiB beyond 1 GiB of free
memory; the largest source of Ziran needs 245 MiB. `python3 tests/windows/run.py`
covers the rules, `python3 tests/windows/build_time.py` a whole app.
