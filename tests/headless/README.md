# Headless build evidence

Run through `desktop_run` in the canonical checkout:

```sh
python3 tests/headless/run.py --build-dir build \
  --output tests/benchmarks/platform-runners/headless.json
```

The check freshly resolves/builds the compiler, execution hosts and data provider,
then checks their transitive `ldd` dependencies. It retains commands, build
failures, library results, artifact digests and host identity in the report.
Earlier reports remain in `prior_attempts` when evidence is refreshed.
Display headers and linker flags belong to view providers, including when a
headless data provider is built directly.

On a machine without X/Wayland libraries, also pass
`--require-display-free-host`. A dependency check on a desktop does not satisfy
that separate acceptance criterion. The flag fails when display libraries are
available on the host. An unset DISPLAY alone does not establish their absence.

For a runtime-only proof on the named SSH host, first arrange a slot to rebuild
stale outputs in the normal `build/` directory and compile the console image:

```sh
make -j1 build/ziran-run build/zx-data.so
./ziran build examples/hello-world/main.ts --target zx -o build/hello.zx
python3 tests/headless/remote.py --image build/hello.zx \
  --output tests/benchmarks/platform-runners/headless-build-host.json
```

The remote proof checks `/sbin/ldconfig` before transferring anything. It rejects
display, GL and input libraries on the host, recursively records `readelf -d`
NEEDED entries for the runner, data provider and their libraries, and transfers
only those artifacts and the image. It uses the bundled ELF loader and compares
two remote executions with Omega. Remote files stay in one temporary directory
and are deleted on success or failure. This proves execution, not compilation
on that host. The console image does not exercise the data provider's APIs;
its dependency closure is audited separately.

The Build-host receipt currently **fails**: a live `/sbin/ldconfig -p` inventory
found display/input libraries installed. `ldconfig` was absent from the SSH PATH;
a failed command piped through a library-name filter must not be treated as an
empty inventory. No runtime artifacts were transferred and no remote directory
was created. Current runner outputs also need a scheduled rebuild. This receipt
does not close headless acceptance or establish a same-image execution result.

The coordinator's replacement acceptance method checks the actual link and
runtime dependencies on Omega. A machine without display libraries is no longer
required for this method. Keep `remote.py` available for a future such machine.
After the combined-slot grant, rebuild stale outputs and compile both images:

```sh
make -j1 build/ziran-run build/zx-data.so build/ziran-compile
./ziran build examples/hello-world/main.ts --target zx -o build/headless-console.zx
./ziran build tests/headless/data.ts --target zx -o build/headless-data.zx
python3 tests/headless/trace.py
```

`trace.py` compares a normal untraced invocation with the exact same images
under `strace -f -e trace=openat,open,execve`, with glibc
`LD_DEBUG=libs,files` as an independent loader-level view. The tracee alone
receives the loader variables through strace's `-E` option. Headless images
select providers normally; the test does not supply a reduced provider
configuration. Both modes run with display variables unset. The data image
writes/reads a string and increments a SQLite value across two processes
in isolated temporary profiles.

The receipt retains recursive ELF NEEDED entries for the runner, data provider
and every existing DSO observed in either trace. Any display, GL, input or
toolkit library named in a syscall attempt, loader search or load fails the
gate. Temporary logs are streamed through the parsers, then removed along
with test profiles. Log hashes, counts, attempted paths and provider names
remain in `headless-trace.json`. The Build-host rejection is retained
separately; the production Mesh VPS rejection (X11 present, 666 MB free) is
attributed to the coordinator's report without accessing that host again.

Strace was initially unavailable, and this session's sudo installation failed.
The coordinator briefly authorized loader-only tracing, then reported that
the owner installed `/usr/bin/strace` 6.13 and verified tracing under
`desktop_run` (receipt `1baa8865a7ed5dd23c86499f6655caedb685`). The latest
assignment, `s169-platform-strace-installed-20261221`, requires both views.
No security-setting change is needed. The current-tree proof passed in the
granted window: eight processes produced matching normal/traced output, the
SQLite counter persisted between processes, and neither trace view attempted
display, GL, input or toolkit libraries. The recursive ELF closures also passed.
See `tests/benchmarks/platform-runners/headless-trace.json`, including its prior
failure and named uncommitted shared compiler paths. This establishes the
coordinator's replacement method on Omega; the rejected remote-host result
remains separate.

The freshness query checks all real build dependencies. It excludes only
Make's order-only `ziran-compiler-mode` target, which changes the executable
bit and otherwise always makes `make -q` report stale. The check verifies
that executable bit directly.

Temporary profiles require `TMPDIR` to name an existing writable directory.
The remote host must also define `TMPDIR` before its temporary transfer is
created. Missing prerequisites are errors: neither check selects another
temporary root, tool, host or execution method. Optional CLI defaults retain
their documented meanings. A remote runtime transfer requires exactly one
bundled ELF loader; missing or ambiguous loaders are reported explicitly.
