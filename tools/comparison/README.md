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

For packaged dependencies that are outside Git, add an `archives` list to a
snapshot. Each entry has `name`, `category`, `archive` (an existing tarball),
`integrity` (the exact SHA-256, SHA-384 or SHA-512 SRI value from its lockfile),
and optionally `archive_prefix`, `roots` and `exclude`. For example:

```json
{
  "name": "npm/@noble/hashes",
  "category": "browser-packaged-dependencies",
  "archive": "/absolute/path/to/cached-package-tarball",
  "integrity": "sha512-<exact base64 digest from package-lock.json>",
  "archive_prefix": "package"
}
```

Archives are streamed without extraction and must match the declared integrity.
Paths cannot escape the declared prefix; duplicate entries are rejected and
nonregular entries are disclosed without following them. Keep the lockfile and
its hash in the comparison evidence. A verified tarball accounts for published
payloads, including generated JavaScript and declarations; it does not account
for install-time output or identify which files enter the application. Separate
runtime packages, compiler packages, development packages and optional packages
for other platforms. Account for native dependencies separately.

Keep application code, composed applications, reusable modules, runtime,
compiler, development tooling and tests in separate categories. Include each
shared dependency once. Count the same scope on both sides, review the disclosed
Gitlinks and record any missing native or package dependencies. Full repository
counts are conservative scope counts, not a compiler dependency graph.

Source totals include C definition files (`.def`), such as the shared ZX
instruction bodies included by the interpreter and native compiler. Include
these files in the declared scope when they enter a measured build.

Physical lines and nonblank lines include comments. Source bytes and hashes are
also retained because different formatting changes line counts. Translation,
asset and configuration files remain in the per-file account but do not enter
source totals. These measurements alone establish neither feature equivalence
nor a performance or code-size improvement. Compare full behavior and dependency
closure before drawing those conclusions.

`snapshot_sha256` hashes every selected file's component name, path and content
hash in order, including assets and configuration. Working-tree and archive
content is revalidated after all components are read; this does not change the
aggregate hash.
