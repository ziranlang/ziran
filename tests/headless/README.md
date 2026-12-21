# Headless build evidence

Run through `desktop_run` in the canonical checkout:

```sh
python3 tests/headless/run.py --build-dir build/platform-runners \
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
