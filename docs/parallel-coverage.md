# Working on SDK modules in parallel

Before scheduling a long run, check the files an edit will touch from the SDK root.

```sh
python3 -B scripts/coverage_scope.py impact tools/web/build.ts modules/gdx src/compiler/machine
```

Each row shows the revision sampled for that suite and the requested paths in
its current input manifest. Directory names match complete path components.
The command reports unknown scope and exits unsuccessfully if capture fails.
It covers CSS, HTML, React, JavaScript and TypeScript. New files can change
membership, so check again after adding files or changing build rules.

For a running libGDX comparison, query its specific `libgdx-stages-*/manifest.json`.
The same command accepts `before.json` from the local diagnostic below.

```sh
python3 -B scripts/coverage_scope.py impact --manifest "$manifest" modules/asm/arm32.inc modules/asm/tests src/compiler
```

`capture` lists the suite's source inputs, `additional` covers extra dependencies
and `observation` includes files discovered when staging the tools. A file can
belong to several groups. The command shows modified and untracked paths as
they were at capture time. Committing those paths can change tracking metadata
even if the contents stay identical. The command reads the saved manifest once
and never starts a fresh build. A malformed or partial manifest fails the check.

These records cannot predict changes to directory membership, generated inputs
or build rules. A path with no recorded overlap may still enter a later capture.
The runner checks its own live inputs and tool identity throughout the run.

The libGDX manifest uses the Java compiler dependency list, browser header
candidates and the packages reached by the Java, JavaScript and Lua clients.
The staged tools retain their build identities. The live input check follows
package manifests, new source files, local configuration and runtime reads.
An unrelated compiler test or a package changelog can change independently.
The browser host cache reads all header candidates under `src` on a miss, so
even new `.h`, `.inc` and `.def` files there can change build inputs. File
hashes and Git tracking metadata both matter. A traced read outside the
manifest still fails verification.

Continue independent edits, focused tests and pushes. Coordinate writes to the
same file or output with its owner. An overlap matters during a measurement
that reads those inputs. Keep heavy jobs within the host budget.

Run one local diagnostic with a fresh output directory outside the SDK.

```sh
python3 -B scripts/coverage_scope.py run css "$TMPDIR/css-check"
```

The command records `before.json` and `after.json` with the actual Git revisions.
It keeps the runner's result as `diagnostic.json` only if the captured paths and
hashes match. On drift, inspect the reported paths and repeat the affected test
when those inputs settle. A failed run is never retried automatically.

This checks input stability at the two endpoints. It cannot detect a file
changed and restored in between. Local runs may include drafts and use the
runner's default case limits. Keep the full validation, backend checks and
single-revision requirements for integrated and published measurements.
