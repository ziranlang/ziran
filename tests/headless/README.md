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
