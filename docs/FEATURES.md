# Feature registry

`ziran features` and `ziran features --json` expose tested feature contracts in
the installed compiler. `ziran features --id ID --json` returns one stable
entry. The checked-in [FEATURES.json](FEATURES.json) must be byte-identical to
the command output, and [tests/compiler_inventory_cases.zi](../tests/compiler_inventory_cases.zi) validates:

- stable, unique, sorted IDs;
- syntax, status, limits, rejection behavior, and target support,
  including explicit unsupported experimental targets;
- referenced tests, conformance IDs, and diagnostic codes;
- every accepted example from source and saved IR with `ziran check --target`
  for every advertised supported or experimental target; and
- rejection of every negative example.

After changing the registry, regenerate `docs/FEATURES.json` with
`build/bin/ziran features --json > docs/FEATURES.json` from a rebuilt checkout.

Per-target `limit` entries are contracts, not parity gaps. C and Go compile
the same retained programs with the same observable behavior except where a
difference is inherent to the target: CPU `#parallel` regions (threads on C,
serial with a downgrade marker on Go), mutable `TextView` backing bytes
(borrowed on C, snapshotted on Go), and native assembly forms.

The Go source converter's roundtrip coverage is tracked separately. For
example, an exporter-marked CPU region can be reconstructed as `#parallel`,
while the same loop without that marker has no recoverable parallel intent.
See [Go source conversion](IMPLEMENTATION_STATUS.md#go-source-conversion) for
coverage of entry and import adapters and the remaining native ABI gaps.

The registry is intentionally incremental. Its 16 contracts cover compile-time
assertions, laws and execution, CPU parallelism and the explicit GPU device Gap,
checked printing, heap allocation, named imports, integer width conformance
and implicit widening, automatic vector cleanup, local `TextView` mutation
checks, vector moves through record fields, indexed paths, and checked record
references, procedure defaults, procedure values, and
architecture-specific assembly with a portable body.
ZX preserves that assembly through saved IR and supports optional native
selection and explicit target-only procedures. Supported native template
forms and target limits are listed under `native.assembly` in the registry.
The registry is intentionally incremental and does not claim complete
feature coverage; the language reference is docs/LANGUAGE_DIRECTION.md.

The registry lists only shipped, tested contracts. Roadmap work such as the
tsgo-based `ts2zi` converter, the `zi2ts` exporter and the IR-level round-trip
gate gets registry entries only when it ships; until then it is described as
[planned target state](IMPLEMENTATION_STATUS.md#planned-target-state).
