# Module repositories

The compiler and execution engine live in the main Ziran repository. Optional
modules live under `modules/`, and apps live under `apps/`. Importing a protocol
or helper does not enable a host provider, choose an account or start networking.

| Path | Ownership | Reason |
| --- | --- | --- |
| `modules/mesh` | [Mesh module](https://git.waozi.xyz/ziran/mesh-module), Git submodule | Independently versioned Mesh protocol/client implementation; full port in progress |
| `modules/mui` | [Material UI](https://git.waozi.xyz/ziran/mui), Git submodule | Reusable theme and components with their own development history |
| Other `modules/*` | Main Ziran repository | Small shared helpers, compiler/runtime contracts and optional host providers |
| `apps/entity`, `apps/habits`, `apps/lumi` | Independent application repositories, ignored by the main repository | App business rules and assets stay outside the execution core |

Initialize the pinned modules in an existing checkout:

```sh
git submodule update --init --recursive
```

Module development happens in the checked-out module directory on `master`.
Verify, commit and push the module first. Then stage its path in the main
repository and commit the new pointer. The pointer fixes a source revision;
builds never update it automatically. Each module retains its own earlier
history extracted from the main repository. Small helpers do not need a
separate repository merely because they are imported by more than one app.

The module source paths remain stable. SDK peer imports are explicit in source;
there is no new package-resolution scheme or copied dependency tree. New large
reusable modules can acquire their own repository at the same path when their
API and ownership justify independent releases. Generated output stays ignored
in the SDK's `build/` directory.
