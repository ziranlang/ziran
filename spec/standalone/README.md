# ZX01 standalone wire conformance

This package contains the evolving ZX01 specification, its canonical C99 wire
headers and an independently buildable conformance CLI. It uses the exact files
consumed by the SDK; there is no copied opcode schema or alternate image format.
The source mapping preserves paths for a subsequent repository/history export.
Repository creation and the eventual SDK dependency arrangement are separate
coordination steps.

Until that migration, the source paths named in the manifest remain canonical
in Ziran. After the coordinator creates the independent repository and exports
history, consumers should pin an exact revision there and include those same
wire headers through their declared dependency. The SDK must switch to that
dependency in one coordinated change, retaining its production adapters and
wire identity. Do not maintain regenerated SDK copies or let consumers silently
select a different schema. The inventory identifies the exact pre-split bytes;
it is provenance, not a substitute for pinning the independent revision.

From the Ziran checkout, export to a new durable directory outside the checkout:

```sh
python3 spec/standalone/export.py --output /absolute/path/to/zx01-standalone
```

The explicit mapping in `spec/standalone/manifest.json` is the complete export
contract. Export copies bytes without rewriting sources and creates a sorted
`SOURCE-INVENTORY.json` recording each canonical source, destination, byte length
and SHA256. `SOURCE-MAPPING.json` preserves the mapping itself. Export does not
invoke Git, create repositories, build the SDK or read production artifacts.
Keep these files for provenance when the coordinator exports repository history.

In the exported directory:

```sh
make -j1
./build/zx01-check --help
./build/zx01-check application.zx
make -j1 check
```

The CLI build requires only Make and a C99 compiler with the standard C library.
The conformance suite additionally needs Python 3 and its standard library.
Neither requires Ziran, its compiler or engine, Node, npm, a provider, a generated
reader, `libzx.a`, a network connection or a production build. `CC`, `CPPFLAGS`,
`CFLAGS`, `LDFLAGS` and `PYTHON` can be set on the Make command line. Linux sanitizer
verification uses:

```sh
make clean
make -j1 check CFLAGS='-std=c99 -pedantic-errors -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie' LDFLAGS='-fsanitize=address,undefined -no-pie'
```

To check existing real encoder output without compiling or executing it:

```sh
python3 conformance.py --reader build/zx01-check --oracle build/zx01-ssa-oracle --saved-image /absolute/path/to/application.zx
```

The JSON report includes fixture counts, the verified source inventory digest
and SHA256/layout of each supplied saved image. Fixtures are binary files written
directly by the existing generators into a temporary directory. Add
`--fixtures /absolute/path/to/new-corpus` to retain the binary files and a manifest
of their exact hashes, case names and expected acceptance. They cover valid
and malformed revision 1/2 descriptors and exports, SSA/CFG availability and
dominance, import declarations, memory operand types, callable signatures,
direct calls, closures, argument packs, compatibility intrinsic frames and exact
result proofs, plus the specification's
reference vector and malformed containers. The graph oracle checks 15,349 small
graphs and a 10,000-block chain. Running `make -f spec/standalone/Makefile check`
from the SDK root uses exactly the same canonical files without exporting.

Callable descriptor fixtures also preserve a signature and its properties through
flag `0x20` and an earlier object record. They check exact starts, direct object
tags, optional-mask ordering, legacy encodings and byte truncations. This is type
metadata shared by all frontends and consumers; it defines no execution behavior.

The CLI accepts one `.zx` file. Exit 0 means the documented checks passed and
prints a JSON layout; exit 1 rejects malformed wire data; exit 2 reports command
usage or file I/O failure. JSON names the checked scope and reports
`semantic_complete: false`. Passing this checker is not authorization to execute
an image. It checks container bounds, canonical instruction framing, descriptors,
selected table references, CFG/neutral SSA, import ABI declarations, memory
operand types, signatures, direct-call/closure agreement, argument pack uses,
compatibility intrinsic selectors and operand roles, and exact result proofs.
It does not execute guest instructions or resolve providers.

Remaining semantic gaps are explicit: general non-memory instruction type
agreement, module dependency cycles and host/provider availability are unchecked.
The production loader remains responsible for these checks. Host availability and
authorization are separate from portable declaration conformance. Nonempty
location tables are framed, without claiming current engine execution support.
The package is an independent wire conformance boundary, not a complete semantic
verifier or evidence of full runtime neutrality.

The compatibility schema records existing legacy wire IDs and selectors so both
readers reject the same malformed records. It adds no language behavior to the
neutral runtime contract. Adapter extraction may retire entries; it must preserve
remaining IDs and reject retired holes. The builtin declarations retain their
existing attribution and order. Production adapters consume the same declarations.

See [the normative image specification](docs/zx/image.md). BSD 3-Clause terms and
attribution are preserved in [LICENSE](LICENSE).
