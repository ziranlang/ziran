# Neutral app-link protocol evidence

Run `python3 tests/app-links/run.py` from the SDK checkout. It restores the exact
fixture dependencies, runs real ZX consumers, builds the source-zero notes
provider from current C99 module code, installs it into a temporary private app
registry and discovers/reads/releases it through the real apps host provider.
The installed client imports `ziran/app/links` and `ziran/process/process`
from the pinned SDK snapshot, including their exact RPC and Bytes peers.
The temporary registry is removed on exit. The owner installation is unchanged.

`protocol.ts` compares registry and scoped service event traces and exact wire
strings against the BSD original TypeScript fixture. `reference/provenance.json`
names its upstream revision, original hashes and type/import-only adaptations.
Cases include duplicate registration, ambiguous ownership, stale named revisions,
unrelated provider refresh, replacement registration, scope mismatch/revocation,
request replay/content collision, pending polling, pending queue admission,
32-receipt eviction, provider identity changes, boundary values and UTF-8/astral
text. Session edits use explicit views; unknown views and non-ASCII round digits
are rejected. `utf8.lua` exercises shared JSON byte-string decoding and rejects
trailing NUL input without truncating it.

The six generated frontend clients live in
`examples/module-libraries/entries/app_links`; run their verifier with
`--module app/links`. This evidence exercises portable C module bodies on the
Linux ZX host. The complete differential protocol also passes on Linux and
Chromium using the same portable web image:

```sh
./ziran build tests/app-links/protocol.ts --target web -o /tmp/ziran-links-browser/protocol/client
./ziran run /tmp/ziran-links-browser/protocol/client-web.zx --sdk-from tests/app-links/protocol.ts
node tests/benchmarks/core/browser.mjs /tmp/ziran-links-browser protocol
```

The browser harness expects `/tmp/ziran-links-browser/protocol.txt` to contain
`PASS app links legacy-wire registry scope receipts sessions transport` followed
by a newline. This does not establish mobile installation or browser host I/O.
