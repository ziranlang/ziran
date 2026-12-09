# Source accounting

Run `python3 tools/source-account.py MANIFEST --output PRIVATE_OUTPUT.json` to
record source counts and content hashes from explicit Git commits or current
working trees. Keep manifests and measurement results outside project folders.

The manifest lists snapshots, each containing named components:

```json
{
  "snapshots": [{
    "name": "original",
    "components": [{
      "name": "application",
      "category": "app",
      "repository": "/absolute/path/to/repository",
      "revision": "full-commit-id",
      "roots": ["src"],
      "exclude": []
    }]
  }]
}
```

Omit `revision` to read the current working tree, including nonignored untracked
files. Repository paths may also be relative to the manifest. Roots and excludes
are exact relative path prefixes. Declare every independently versioned module
as its own component; parent Git trees contain only its Gitlink. Overlapping
components in one snapshot are rejected instead of silently counting files
twice. The output records omitted symlinks and working-tree deletions.

Keep application code, composed applications, reusable modules, runtime,
compiler, development tooling and tests in separate categories. Include each
shared dependency once. Count the same scope on both sides, review the disclosed
Gitlinks and record any missing native or package dependencies. Full repository
counts are conservative scope counts, not a compiler dependency graph.

Physical lines and nonblank lines include comments. Source bytes and hashes are
also retained because different formatting changes line counts. Translation,
asset and configuration files remain in the per-file account but do not enter
source totals. These measurements alone establish neither feature equivalence
nor a performance or code-size improvement. Compare full behavior and dependency
closure before drawing those conclusions.
