# Ziran intermediate representation (`.zir`)

ZIR is the checked, versioned module format. `ziran ir --root src -o out
src/main.zi` writes it after semantic checking; `ziran inspect` reads it.
C and Go exporters consume ZIR directly. The ZX linker lowers checked modules
to LIR, verifies and optimizes LIR, then emits executable ZX.

## Checked module data

Modules retain import and export identities, resolved types, constants,
procedure signatures and bodies, checked expression graphs, source spans,
foreign declarations and host capability requirements.
Foreign projections retain their declaration module, so importing an action
does not create another host capability. This metadata is part of format 70.

Named and default arguments retain source evaluation order and their checked
parameter indices.
Generic declarations retain template and specialization identities. Unbound
`type_info` queries remain structured expressions in generic templates;
consumers substitute the bound type and fold each query during specialization.
Concrete procedures contain ordinary literals or metadata-array indexing.
The reader validates the query property and its optional field-index reference.
These retained generic reflection expressions use format 74.
Format 75 adds typed compile-time record parameters and unexpanded record
insertion expressions in templates. Concrete records retain ordinary checked
fields and canonical value arguments, so source and saved IR specialize with
the same type identity and declaration scope.
Format 76 retains ordinary `#go_variadic` procedure metadata. The final
parameter remains a checked slice; Go export and method adapters expose it
as `...T`, while ordinary Ziran calls continue to pass one slice.
Owned callables retain their erased ABI, concrete environment construction,
invoke and cleanup procedure values, and invocation-local borrow provenance.
Consumers recheck capture types and provenance along with ordinary moves.

Format 78 retains each declaration's `type_of` operand as a structured,
unevaluated expression root. Checking uses its expression graph to resolve
the declared type. Expression rewriting and linking preserve the root;
runtime lowering does not evaluate it.

Format 79 retains a canonical symbolic contract for each generic procedure:
binders, lexical bindings, nominal type and callee identities, inferred
expression types, argument positions, and required callback or record-field
constraints. Unsupported symbolic operations retain an explicit incomplete
contract; TypeScript API projection reports the operation instead of inventing
a type. Consumers rebuild and compare the contract during checking. Missing
or changed contracts are rejected. Declaration owners use routes through the
module's import graph, so package aliases can rebind module names without
changing the contract. Module records also retain their standard
library identity, so relocating saved modules preserves canonical generic
`Vec` and `Option` declarations.
Concrete generic instances retain their declaration module and name, checked
against their specialization identity. The original module spelling used to
generate that identity survives package rebinding. Declarations keep their
original name when colliding file-private names are rewritten. TypeScript source export uses
the checked declaration for calls. Entry linking drops these source references
when it discards the generic declarations and keeps only concrete code.

Format 80 retains explicit native pointer storage views on converted procedure
parameters and results. The reader validates their positions and pointer types.
API and source export preserve authored `NativePtr` signatures after conversion
and saved-module relocation; unmarked references keep their checked inference.

Format 81 retains normalized authored cleanup scopes separately from the
executable body. Stable statement identities link authored nodes to checked
expressions, including the initializer that evaluates a return before cleanup.
TypeScript source export restores lexical `try/finally` registration and LIFO
cleanup without replaying source text or recognizing duplicated cleanup code.
Checked match lowering mirrors its generated headers around those retained arm
bodies. Their identities preserve per-arm cleanup and `#through` sequencing in
TypeScript source export, including nested matches.

Format 82 retains filters on pending local `using` declarations in generic
procedures. Specialization applies those filters before lowering promoted field
references.

Format 83 retains selected `#load` expansions with their parent expansion,
source identities, relative request and insertion position. Source export can
restore nested and interleaved companion files, including empty files, after
saving and loading a module. Renamed private procedures, constants, types and
globals retain their original declaration names, so source projection can
distinguish equal names in different files. The reader validates the load tree
and nesting limit. This metadata describes selected expansions; it does not
recover discarded build-condition branches. Checked-module caches use revision 3.

Private parser caches use their own versioned payload and retain the authored
source graph, including build-condition branches and proof syntax. Restoring a
parse does not establish semantic or proof evidence; the source checker still
validates those obligations. Public checked IR retains its selected graph.

Format 86 retains opaque nominal identities on type declarations. Checked
field and result types can refer to those declarations when their names are
private or shadowed in a consuming module. The reference survives inference,
package rebinding and serialization; it does not export the declaring name.
These references are internal to checked IR; source obtains such types through
inference or `type_of` on an accessible value.
Format 87 retains explicit literal-body edges in generic declarations. Each
edge names a private body in the same lexical file with the same type binders;
the reader rejects orphaned bodies and mismatched contexts. Specialization
creates concrete invoke and cleanup functions before checking their captures.
Concrete executable bodies cannot retain unresolved literal edges.
Format 88 extends generic contracts with nested body identities and lexical
capture edges. Bodies share type constraints while retaining separate parameter,
expression and binding scopes. Owned captures require ownership-safe storage;
scoped captures retain the captured places. Internal literal bodies are checked
in their enclosing declaration's context. Consumers reconstruct these
relationships before comparing the saved contract.
Format 89 distinguishes generated callable ABI signatures from authored
procedure types. The reader validates their hidden erased-state parameter.
Source converters reconstruct typed arrows from checked invoke and capture
identities and omit these internal ABI declarations.
Format 90 retains named owned and scoped callable applications, including their
signature identity. Consumers compare each application with its erased invoke
and cleanup ABI; a mismatched application is rejected.
Checked snapshots use revision 9 and parser snapshots use revision 5.

Architecture-specific `#asm` metadata accompanies the checked portable body.
C and Go can select supported variants; ZX uses the portable body. See
[assembly](USAGE.md#assembly-with-a-portable-body).

Law records carry structured evidence and proof graphs. Consumers validate
proof certificates against checked bodies; cached evidence alone cannot
prove an obligation. See [laws](LAWS.md).

## Validation and lifetime

The reader validates the format, lengths, references and expression graphs.
Builds recheck saved modules. Use the same toolchain to write and consume a
module; ZIR is a compiler interchange format. Linked [ZX](ZX.md) executables
are the portable distribution format.

Private compiler snapshots use the separate `ZIRC` version 9 schema. They retain
the checked expression flags for moves, global bindings and owned text results.
Restoring a checked graph also requires its current import links, checking
options and graph-wide native symbol names before emission. Public `.zir`
inputs continue through the ordinary reader and semantic checker.

Process pointers, context identities and scratch storage are never serialized.
Source spans remain available for diagnostics. See [compiler embedding](COMPILER_API.md)
for context ownership and [current support](IMPLEMENTATION_STATUS.md) for target limits.
