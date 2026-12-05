# Native TypeScript and TSX

`.ts` and `.tsx` are source frontends of the Ziran toolchain. Native and
browser builds route the supported subset through `ts2zi`, which parses and
type-checks the project with Microsoft's pinned TypeScript Go compiler
(tsgo) and lowers it to ordinary Ziran source. The common checker, borrow
checker, saved `.zir` format and C, Go, portable ZX, native ZX and Wasm paths
apply to that source. There is no JavaScript engine or React runtime. The
experimental `tsx2zi` command has been removed.

The Kryon migration is still in progress. Owned and scoped capturing callables
use the common checked IR. The complete component authoring contract, keyed
mounting integration and UI package migration remain open work.

Everything up to the roadmap section describes the subset that ships today.
The target is whole TypeScript projects with full TypeScript semantics; see
[roadmap: full TypeScript projects](#roadmap-full-typescript-projects).

## Commands and imports

Use the ordinary commands, for example:

```sh
ziran check --root src src/main.tsx
ziran ir --root src -o build/ir src/main.tsx
ziran build --target=c --exe --entry main:main --root src -o build/c src/main.tsx
ziran bundle --entry main:main --root src -o build/main.zx src/main.tsx
```

Project commands discover `.zi`, `.ts` and `.tsx` together. Module names must be
unique across source extensions. Package exports and lockfiles resolve imports
in the same way as Ziran imports; an import of a Ziran module reads its actual
checked declarations. Do not write a duplicate TypeScript interface for a
Ziran record or action.

Native declaration discovery follows named imports and namespace member uses,
including the types reached by their checked signatures. An unrelated native
export with an unsupported type does not block those imports. Passing,
reflecting on or exporting a namespace requests its complete visible API;
requested unsupported signatures still produce a diagnostic. Re-exports keep
the importing package's visibility throughout native lookup.

Conversion leaves the selected package map unchanged. When a package map is
active, `ts2zi` publishes `package-map.tsv` beside the checked generated
sources; ordinary `ziran` commands select it automatically. Direct compiler
consumers of those sources use that map with `sources.map`. Prelude discovery
and checking use private maps, so a failed or repeated conversion cannot add
temporary or stale generated paths to the project's input map.

Exported native globals retain their declaration's record and callable types,
including pointers, arrays and generic storage, across different import aliases.
Reading or updating that storage uses the same native ownership checks.

Exported native foreign procedures use the same checked calls as Ziran actions.
Native variadic parameters (`..T`) project to TypeScript rest parameters
(`...name: T[]`); `..any` projects to `...name: unknown[]`.
Namespace imports, named aliases and native re-exports preserve their signatures,
ownership annotations and external ABI. Host capabilities retain the declaration
module's identity and normal `--bind`/`--bind-host` behavior through saved IR.
For a C build with a native host, an unbound capability calls the original
declaration's linker symbol; importing it does not rename the native ABI.

```tsx
import * as Model from "model";
import { Half } from "arithmetic";

interface LabelProps { value: number; }
function Label(props: LabelProps): number { return Half(props.value); }

export function main(): s32 {
    const snapshot: Model.Snapshot = Model.Read();
    return s32(Label({value: snapshot.value}));
}
```

Imports have module scope regardless of declaration order. Namespace imports
and named imports with `as` aliases are supported. Paths beginning with `./`
or `../` select a source file relative to the importing file, including its
extension. In a project, relative imports stay inside the owning package.
In Ziran, `#import, file "screens/home.tsx";` imports a TSX module from a
relative path. Default imports, re-exports and JavaScript packages are
unsupported.

At native procedure boundaries, named functions support typed parameter defaults,
evaluated only when omitted.
Initializers use declaration-module scope and can call checked native procedures;
they cannot read the function's parameters. This follows native Ziran defaults.
The native default `origin: Source_Code_Location = nativeCallerLocation()` receives
the authored caller's filename, line and column, including ordinary JSX calls.
Two components on the same source line have distinct columns. Defaults on
arrow functions and procedure type signatures are currently rejected.

Modules using managed closures bind supplied callback and scalar arguments from
the same checked call frame. Omitted arguments become `undefined`; a default runs
only for an omitted or explicitly `undefined` argument, never for `null`, `false`
or zero. Defaults run in parameter order and may read earlier parameters or create
closures over later parameters. Captured parameters keep their temporal dead zone
until initialization. This also applies to managed class constructors, methods
and async functions; an async parameter initializer that throws rejects its promise.
Rest parameters with supported managed array element types collect the remaining
arguments into a fresh array on each invocation. An empty rest parameter is an
empty array. Captures and async suspension retain that array's identity and writes.

Managed async functions produce traced Promise handles. Supported `Promise<T>`
locals, captures, parameters and returns retain identity across suspension;
nullable handles support nullish selection. Returning another native Promise
adopts its fulfillment or rejection through queued jobs, including an already
settled Promise. Resolving a Promise to itself rejects with a TypeError object.
These handles also cross checked TypeScript module imports. Short-circuit and
conditional operands evaluate only in the selected branch; checked calls and
captured reads in loop conditions repeat at each condition evaluation.
This does not provide the `Promise` constructor, its methods or arbitrary
user-defined thenables.

Managed modules also have the supported object, array, closure, class and async
operations exercised by `tests/native_tsx_cases.zi`. Strings in these modules use
JavaScript UTF-16 units, and supported objects and arrays preserve shared identity.
The native types and operations below describe the checked native boundary;
they do not describe every managed TypeScript operation. Full language and
standard-library coverage remains on the roadmap.

## Types and values

- `number` is native IEEE 754 binary64 (`float64`). Integer-spelled ordinary
  numeric literals are also binary64; `5 / 2` is `2.5`. No integer type is
  silently substituted for TypeScript `number`.
- `boolean` is native `bool`. `string` is an immutable borrowed UTF-8 byte view,
  with native `.count`; it is not a JavaScript UTF-16 string object.
- `NativeRef<Native.Record>` names an explicit checked native reference type.
  `nativeRef(place)` borrows an address, `nativeDeref(reference)` reads its
  pointee and `nativeSet(reference, value)` writes it through the common checks.
  References follow native
  lifetime rules and cannot be captured by an owned callback. These are native
  intrinsics with TypeScript syntax; no runtime wrapper or second representation
  is allocated. Ziran modules retain their ordinary pointer syntax.
- `NativePtr<T>` is raw pointer storage whose zero is `null`: record fields,
  module globals, locals that start empty, array, slice and result-tuple
  elements, mutable pointer parameter slots, and the parameters and results
  of `#foreign` C procedures. An indirect reference points to this storage.
  Narrow it with
  `=== null`, then read and write through `nativePtrDeref(pointer)` and
  `nativePtrSet(pointer, value)`. `NativePtr<void>` is an opaque address and is
  never dereferenced.
  Explicitly authored pointer parameter and result types survive conversion,
  saved IR, API generation and source re-export without changing their brand.
- `NativeNullableRef<T>` is a by-reference parameter, result or local binding
  that may be `null`; after `=== null` narrows it, it is an ordinary `NativeRef<T>`.
  Checked Ziran declarations project a pointer parameter this way when the
  procedure compares it with `null` or declares a default. A pointer result
  is nullable unless every return proves the address of a local or parameter
  slot, or returns an unchanged non-null reference parameter whose slot
  address does not escape. Indexed and member addresses remain conservative.
- `NativeNullableProcedure<F>` is a procedure-typed field or global whose zero
  is `null`. Call it after narrowing.
- A non-null assertion `pointer!` on `NativePtr`, `NativeNullableRef` or
  `NativeNullableProcedure` storage states that the value is set, as Ziran's
  unchecked pointer access does. It adds no runtime check, and it stops with
  `ts2zi.native.non_null` on any other value.
- A parameter typed `NativeInput<Record>` accepts a partial record literal
  whose missing fields are zero. The function copies it once with
  `let record = nativeInit<Record>(parameter)` and uses that copy.
- A module-level `const` initialized with a number, `bigint` or string literal
  is a Ziran compile-time constant; a multi-line string ending in a newline
  becomes a `#string` block.
- `export const Mode = { OFF: 0n, ON: 1n } as const;` together with
  `export type Mode = (typeof Mode)[keyof typeof Mode];` declares a Ziran
  `enum s64`, the shape TypeScript declarations give 64-bit Ziran enums.
- A module-level `let value: T = nativeZero<T>()` is zero-initialized storage.
- `void value;` is Ziran's `unused value`, and `%=`, `|=`, `&=`, `^=`, `<<=`
  and `>>=` update native integers.
- `nativeRef<T>(place)` takes one explicit type argument when the place's type
  has been narrowed.
- `nativeBinary(operator, left, right)` and `nativeUnary(operator, value)`
  retain a checked native numeric type parameter. `nativeScalarAssign(operator,
  nativeRef(place), value)` performs its compound update with one evaluation of
  the place. The operators are literal strings; shifts and bitwise operations
  require native integer types. Contextual integer literals such as `1n`
  retain the generic operand type; the native checker checks their range
  when the procedure is specialized.
- `NativeSlice<T>` names a checked native borrowed slice, including slices
  returned by Ziran actions and `nativeSlice(array)`. It supports native
  indexing with explicit native integers and `.count`, with the same borrowing
  rules as Ziran `[]T`; for example, `view[s64(0)]` reads its first element.
  It is distinct from a JavaScript array object and exposes no array methods.
- `s8` through `s64`, `u8` through `u64`, `isize`, `usize`, `float32` and
  `float64` name explicit native scalar types. Conversions use `s32(value)`,
  `u64(value)` and the other native type names. These follow the existing
  Ziran explicit-cast semantics; they are not JavaScript coercions.
- Native integer types `s8` through `s64`, `u8` through `u64`, `isize` and
  `usize` are TypeScript `bigint`. Use an `n` literal at a typed native
  boundary, for example `const count: s32 = 7n`, or
  `UseID(18446744073709551615n)` when `UseID` takes `u64`. Ziran checks the
  width and signedness from the native annotation or parameter, and rejects a
  literal that does not fit. Integer division truncates toward zero and
  overflow follows native Ziran rules. TypeScript `number` stays binary64, and
  mixing `bigint` with `number` is a type error; convert explicitly with
  `s32(value)`, `u64(value)` or `float64(value)`. Arbitrary-precision
  JavaScript `bigint` values remain open.
- Interfaces declare native records and require every declared field in a
  record literal or JSX props. Imported Ziran records, procedure types and enums retain
  their checked identity. Records use value semantics and native ownership.
  Keep an owned native result in an explicitly typed binding, for example
  `const text: Text = TextCopy("label")` with `Text` and `TextCopy` imported
  from `std/vec`. The existing native convention detaches a `Text` call result
  to a program-lifetime string when the binding has no owned `Text` context.
  Use `TextView(text)` to borrow an explicitly owned binding during its lifetime;
  returning that view from the owning scope is rejected at the authored source.
- A homogeneous tuple such as `[string, string]` is a fixed native array.
  Name a borrowed native slice `NativeSlice<T>`, in declarations and props
  too. `T[]` is TypeScript's array type: tsgo checks it as a JavaScript
  array, so it does not accept a `NativeSlice<T>`. Supported managed arrays use
  their JavaScript representation. Slice literals need backing storage;
  `nativeSlice(values)` borrows the whole backing array, vector, string or
  slice. `nativeSlice(values, s32(start), s32(end))` borrows a checked subrange
  with explicit native integer bounds. Omitting the end borrows through the
  end of the backing storage. These views do not copy their
  elements and cannot outlive their backing storage. General owned-array and
  JSX child-range construction is still open work.
- Native generic records use `Vec<number>` or `Domain.Box<number>` at type
  positions and retain the actual checked Ziran declaration and specialization.
  An `interface Holder<T> { value: T; }` declares a native generic record.
  `interface Window extends NativeZeroInitialized { … }` lets record literals
  omit fields, which start at zero as in a Ziran record.
  Nested type arguments are supported. Generic procedures infer type parameters
  from typed arguments. Native constraints accept a procedure signature such as
  `Equal extends (left: T, right: T) => boolean`, or required mutable fields such
  as `Pool extends { groups: Vec<T> }`; tsgo checks calls before native
  specialization. Parentheses and intersections can combine these constraints.
  Native `zi2ts --module` source export and API declarations share the checked
  generic contract, including lexical bindings, nominal record applications,
  callback calls, field requirements and contextual enum members. Saved ZIR
  rechecks that contract before export. A body whose symbolic operations cannot
  be represented reports an error at the operation. Native API declarations
  also retain numeric operand constraints and scalar overload argument sets.
  Source export and re-import preserve overload groups whose members are
  non-generic procedures with one or more required native scalar parameters
  and a scalar or void result. Symbolic generic calls retain the complete
  visible group in declaration order, including members from directly opened
  modules. Members matching the call's argument count must share a result
  type. Concrete calls retain the selected member and its argument widths.
  A generic that forwards arguments through another generic carries the
  corresponding scalar bounds in source and API projections. Native
  specialization still checks the complete argument tuple.
  With a package map, symbolic calls include package-scoped members only for
  callers in the declaring package. In a module with scalar overloads, source
  export records the order of declarations and `#load` directives in each
  file. Re-import restores the companion paths and declaration scopes, including
  nested and empty companions and their file-private imports, constants, types,
  globals, and procedures. Private declarations in different files can keep
  the same native name. Conditional, inserted, and repeated loads report a
  diagnostic. Generic defaults, optional or readonly constraint fields, and
  generic callback signatures remain unsupported.
- Checked exhaustive matches preserve their invalid-value trap through
  `nativeUnreachable()` from `ziran:contracts`. This statement takes no arguments
  and lowers to native `unreachable`; its TypeScript `never` result marks the
  terminated control-flow path without declaring a native value slot.
- Native value slots require checked types. `any`, `unknown`, `never` and
  `null` are rejected. Use `?` to declare an optional record field or
  procedure parameter. An optional field or parameter accepts omission and
  explicit `undefined`. Narrow with `=== undefined` or `!== undefined` before
  reading the payload, or use `??` to supply a default. Empty strings, zero
  and `false` are present values. The common checker applies native ownership
  and borrow rules to the payload.

Use `===` and `!==`. Equality is checked for compatible native operands, with
native value comparison for supported operands and IEEE behavior for floats.
Coercive `==` and `!=` are rejected. Arithmetic, comparisons, boolean operators,
conditional expressions, record/array literals, calls and indexing use the
common typed expression graph. Unsupported syntax produces a source diagnostic.
Bitwise `&`, `|`, `^`, `~`, `<<` and `>>` require native integer operands and
preserve their checked width and signedness; `number` operands are rejected.
They use TypeScript operator precedence, without JavaScript's implicit 32-bit
number coercion. Native `u64` flags and identifiers retain all 64 bits.

`nativeAt(collection, index)` reads an element with a native integer index,
including a wide index. On a native UTF-8 string it returns a `u8` byte.
`nativeSet(collection, index, value)` writes an array, vector or slice element;
borrowed string bytes remain read-only. `nativeSet` is a statement, so a callback
which writes uses a block body. The same common assignment and borrow checks
apply as for Ziran storage. These operations need no wrappers or extra copies.

Imported module bindings are read-only, as in TypeScript modules. Prefer exported
native actions for domain updates. A mutable native global can also be updated
through `nativeSet(nativeRef(Model.scene), value)`; the common checker verifies
that the referenced storage is mutable and that the write respects its lifetime.

`nativeInit<T>({...})` constructs a checked native record.
`nativeInit<NativeArray<T, N>>([...])` constructs a fixed array with its checked
element type and extent, including when used directly as an index receiver.
Fields omitted from a native zero-initialized record receive their native defaults; the result
has the full record type, so reading an omitted numeric field returns zero.
For example, `nativeInit<Rectangle>({width: 100, height: 40})` initializes `x`
and `y` to zero. Declared required fields remain required, including fields
of TS interfaces. Unknown fields, wrong field types and unsafe ownership
transfers are rejected by the common record checker. This operation uses
ordinary native record storage and introduces no allocation or wrapper.

A JSX prop can construct a full native record from a checked partial literal:

```tsx
<Widget style={nativeInit<Style>({width: 100})} />
```

Omitted native fields receive their native defaults, and the component
receives a complete `Style`.

`BuilderPrint(nativeRef(builder), "Count: %", count)` appends formatted values
to a native `Vec<u8>` through the same formatting operations as Ziran. Each `%`
takes one argument and `%%` writes a percent sign. The format must be a literal;
C/Go conversion suffixes and mismatched argument counts are rejected at the
authored call. Integer formatting writes directly into the builder without an
intermediate owned string. Keep the finished result as a native `Text` for a
bounded owned lifetime, and use `TextView` to borrow its UTF-8 bytes. Finishing
into `string` instead detaches the bytes for the rest of the program, following
the native builder contract.

`NativeRef`, `NativePtr`, `NativeNullableRef`, `NativeNullableProcedure`, `NativeInput`, `NativeSlice`,
`nativeInit`, `nativeRef`, `nativeDeref`, `nativePtrDeref`, `nativePtrSet`, `nativeSlice`, `nativeAt`, `nativeSet`
and `nativeCallerLocation` are reserved intrinsic names. `nativeCallerLocation()` is supported only as a
named function parameter default. The old `*Type`, `&place`, `*pointer`, colon
slice and `#caller_location` source extensions are not TypeScript syntax and
are rejected in `.ts` and `.tsx` modules.

## Functions, statements and JSX

Functions have typed parameters and result types. `export` controls public
visibility. Local `const` and `let` bindings require an initializer. `const`
prevents rebinding; it does not freeze the fields of a record. Blocks, `if` /
`else`, `while`, C-style `for` with explicit assignment steps, `break`,
`continue`, assignment and local compound assignment are supported. Loop steps
execute before a matching `continue` and do not execute after `break`.
Loop identities and continue steps belong to their function; nested callbacks
start a separate loop scope and cannot target an enclosing function's loop.
`for (const item of values)` and `for (let item of values)` iterate native
arrays, slices, strings and vectors. The collection expression runs once.
Existing storage is borrowed for the loop; a fresh owned result is kept in
the loop's scope and released on exit. Mutating or moving a borrowed vector
is rejected. The iteration binding holds an element value; changing a `let`
binding does not replace the element in its collection. Array literals
currently require a typed backing binding before iteration.

Module `let` bindings require an explicit native type and initializer. They
use native global storage and run their initializers once, in source order,
after imported modules initialize. `export` makes the slot visible to other
modules; other slots are private. Module `const` currently supports only
explicit `string` bindings with literal initializers; other types are rejected
until typed readonly storage is implemented in the common IR.

An import cycle through modules without runtime initializers does not create a
startup dependency on itself. A native model can import a TSX view which imports
the model's types and actions, while the model still initializes once. Cycles
between distinct modules with runtime initializers remain startup errors.

Native procedure signatures can appear as field/parameter types or named aliases:

```tsx
type Transform = (value: number) => number;
function Calculate(): number {
    const half: Transform = (value: number): number => value / 2;
    return half(10);
}
```

Noncapturing arrows require typed parameters
and an explicit result type, and accept either an expression or a block body.
They use ordinary native procedure values, including calls through imported
Ziran procedure parameters. Bind to the imported procedure type at that
boundary instead of duplicating it in a local alias; named native procedure
types retain their declared identity. Signatures are checked by the common checker.
Capturing arrows use `Owned<Signature>` from `std/callable`:

```tsx
import { Owned } from "std/callable";
type Action = (value: number) => number;
function Offset(delta: number): Owned<Action> {
    return (value: number): number => value + delta;
}
```

Native source export retains generic procedure literals and reconstructs
concrete checked capture environments as typed arrows, including nested bodies.
Their contextual `Owned` and `Scoped` types preserve native snapshots and
borrowed-place behavior on re-import, including scoped pointer updates.
Source export keeps capture binding identities when TypeScript reserved words
require renaming. Saved checked IR uses the same projection and retains the
identity of generated callable ABI signatures; these internal state declarations
are omitted from source. Generic owned captures project a recursive
`NativeCaptureSafe<T>` bound that preserves the type argument. The bound checks
value records and fixed arrays recursively, recognizes owned Vec storage and
owned callables, and rejects borrowed strings, slices, pointers, foreign records
and scoped callables. Checked substitutions carry the bound through generic
forwarding, including record applications. Named applications such as
`OwnedAction :: Callable.Owned(Action)` and `ScopedAction :: Callable.Scoped(Action)`
retain their signature identity in API declarations, source export and saved
IR. The checker verifies that each retained application matches its callable
ABI before source projection.

The callable owns an immutable snapshot of its captures. Scalars, enums and
records containing only ownership-safe fields are accepted; owned Text, Vec
and other owned callables move into that snapshot. Strings, slices, pointers
and records containing borrowed fields are rejected. Reading a view of owned
capture storage during invocation is valid; returning that view is rejected.
Move and scope cleanup rules apply to the callable, including record fields,
arguments, returns and replacement. One signature accepts different generated
capture record types. The `__tsx_` identifier prefix is reserved for generated
IR declarations.
Invoking an empty callable traps; dropping an empty or moved callable is harmless.

`Scoped<Signature>` borrows captured lexical places for the calling scope. It
uses typed stack storage and a checked invoke trampoline, with no heap-owned
capture or release slot. The callback reads the captured places when invoked;
it does not move their owned values. Mutable captured places and referenced
native models may be updated during that invocation, including through checked
native actions. Captured `const` bindings still cannot be rebound. A callee may
invoke the callback or pass it to another checked Scoped parameter. Transient
props records and local bindings preserve its lexical lifetime. Returning it,
retaining it in global, reference or owned collection storage, taking its address,
or moving an owned capture is rejected. Owned callbacks cannot capture Scoped
values. Foreign procedures cannot take Scoped parameters because their bodies
have no checked no-escape guarantee.

These restrictions follow nested records, arrays and collection element types
without a nesting cutoff. Recursive declarations are checked by their identity;
adding another record layer cannot make a borrowed callback safe to retain.

Native value-record and callable storage does not represent JavaScript classes
or promises; managed modules support the checked class, async and tagged-union
operations described above. Generic record applications retain their declaring module
and file scope: a local `Box<T>` and an imported `Domain.Box<T>` remain
distinct, including inside nested applications. Import aliases for the same
declaration share its identity.

JSX calls an ordinary typed component value with one props record. The compiler
knows no widget names and does not choose a UI library. Qualified component
names, nested components, expression props and children use ordinary checked
calls. The library defines the props and result types. Unknown and incorrectly typed fields are checked against those declarations.
TS interfaces require every declared field. Native Ziran records retain their
declared initialization rules for omitted fields. Duplicate props and mismatched
closing tags are errors.
Empty paired tags and indentation-only content do not add a `children` property.

Use JSX statements for composition. When application logic consumes a component's
immediate result, call that same imported component with its typed props record,
for example `if (Action({model: model})) { ... }`. This preserves its declared
native result without assigning that result to the stock TypeScript editor's
`JSX.Element` type. Both forms invoke the same ordinary typed component value.

Inline JSX text preserves spaces around expressions. Multiline text removes
line indentation and joins nonempty lines with a space. The declared `children`
prop controls evaluation: an aggregate receives positional child values; a
`Scoped<() => void>` prop receives a borrowed child body that the component
invokes synchronously. Nested child calls therefore run inside the container's
begin/end lifetime. The compiler does not insert text widgets or a UI runtime.
Finite aggregate children do not establish general child arrays or component
lifecycle behavior.

Diagnostics retain the authored `.ts` or `.tsx` source span. Frontend caches
preserve the structured expression graph and rerun common checking, including
when an imported Ziran declaration changes. Generated declarations and target
code belong under the normal build output.

## Native contracts

The `ziran:contracts` module declares Ziran's checked native features in
TypeScript:

```ts
import type {Law, Theorem, Proof, CCall, Foreign} from "ziran:contracts";
import {checks, modify, run, typeInfo} from "ziran:contracts";
```

- `declare const Holds: Law<typeof predicate>` introduces a custom
  zero-argument law.
- `Theorem<typeof predicate>` takes a predicate with explicit quantified
  parameters, and `Proof<typeof Claim, [["unfold", typeof helper], "refl"]>`
  supplies its checked certificate in the same module.
- `run(value)` is a top-level `const` initializer evaluated at compile time,
  and `typeInfo<T>()` exposes checked layout values with `bigint` sizes.
- `modify(predicate)` is the first statement of a generic procedure, with
  parameters inferred from typed arguments.
- `checks(expression)` lowers to Ziran's `#checks` for that expression.
- `nativeDefined("FEATURE")` tests whether the native define is present.
  Conditions using it, `nativeTarget` or `nativeOS` lower to `#if`,
  with boolean `!`, `&&`, `||`, `===` and `!==`. Module-level `const`
  bindings can name these guards and refer to other guard constants,
  including imported names. Runtime operands cannot enter a compile-time
  guard.
- `nativeZero<T>()` is the zero value of native storage.
  `nativePtrCast<T>(pointer)` converts a reference or pointer to
  `NativePtr<T>`. `nativePtrAt(pointer, index)` names the element `index`
  places past a non-null pointer, whose fields can be assigned, and
  `nativePtrSetAt(pointer, index, value)` writes it. Neither indexes
  `NativePtr<void>`. `nativePtrFromInteger<T>(address)` makes a pointer from
  an integer address, as `cast(*T)` does.
- `CCall<(value: s32) => void>` and
  `Foreign<(value: s32) => s32, "host_api", "Read">` lower to native ABI
  declarations.

Existing `Owned` and `Scoped` callables and native views keep their checked
lifetimes. A forged, malformed or misplaced contract stops with a
`ts2zi.contract.*` diagnostic at the authored source, and a false law or an
invalid proof fails `ziran check --checks` there too.

## Example project

`examples/workshop_passes` is a typed inventory service in `inventory.ts` and
a JSX view in `app.tsx`. One bundle runs on the native engine and in
WebAssembly:

```sh
ziran bundle --root examples/workshop_passes --entry app:main -o workshop_passes.zx examples/workshop_passes/app.tsx
```

`nativePrint(format, ...values)` writes formatted output through Ziran's
checked `print`, so the format string and the typed values are checked
together.

## Roadmap: full TypeScript projects

Native and browser builds use `ts2zi` with the same pinned tsgo to convert
the supported subset. The browser's Web Worker loads tsgo as gzip-compressed
Go WebAssembly on its first TypeScript build. The `zi2ts` exporter emits
TypeScript from checked Ziran in the reverse direction. The remaining
milestones cover full TypeScript semantics, typed native contracts and
round-trip coverage.

The goal is that a complete TypeScript project, with its `tsconfig.json`,
many modules and packages, is a first-class Ziran input. You keep writing
TypeScript with ordinary TypeScript editor tooling, and the toolchain gives
you checked `.zx` bundles, native executables or Wasm, plus the Ziran source
it generated along the way:

```text
tsconfig.json project ─► ts2zi (tsgo) ─► Ziran modules ─► ziran check ─► .zx, native, Wasm
```

- **tsgo frontend.** `ts2zi` uses tsgo, Microsoft's native Go port of the
  TypeScript compiler, to parse the project, follow its module graph and
  resolve every type with full TypeScript semantics. It first reaches tsgo
  through a pinned Go bridge built as an optional standalone tool with Go
  1.27, so the compiler's C bootstrap needs no Go or JavaScript toolchain.
  Because tsgo is
  written in Go, complete `go2zi` then converts tsgo itself into Ziran, and
  the frontend runs natively with no Go dependency.
- **Ziran source as output.** `ts2zi` writes editable `.zi` modules and an
  inventory of the source files, entry and package names, and publishes them
  only after `ziran check` accepts them. The generated source is ordinary
  Ziran that can be read, diffed, edited and built on its own.
- **One front end.** The generated modules go through the ordinary parser,
  checker, borrow checker and diagnostics; no TypeScript-specific checking
  path remains. Diagnostics point at the authored `.ts` or `.tsx` file, line
  and column.
- **Complete TypeScript.** Modules, interfaces, classes, generics,
  discriminated unions and closures map onto Ziran records, enums, generic
  procedures and callables. `null` and `undefined` become tagged optional
  values, with `?.` and `??` lowered through their branches. `any` and
  `unknown` become checked dynamic values that narrow through `typeof`,
  `instanceof` and type predicates. Objects and closures that escape their
  scope keep JavaScript identity in a managed heap, collected by the same
  precise tracing collector that code converted by `go2zi` uses. Ownership,
  borrow and lifetime rules apply at typed native boundaries. Only constructs
  with no compiled meaning, such as `eval` of arbitrary source, stop with a
  named diagnostic.
- **Round trips with `zi2ts`.** The exporter writes TypeScript from checked
  ZIR. The converters must pass the same three-assertion
  round-trip gate as the Go and C converters: pass-1 semantic equivalence at
  the IR level, a pass-2 fixpoint that reproduces the source and IR exactly,
  and bit-identical IR across repeated runs. See
  [converter pairs](ARCHITECTURE.md#converter-pairs-and-the-round-trip-gate).

The hand-written frontend in `cmd/compiler_tsx.zi` has been removed. Open
steps are listed in [open work](../plans/open-work.md).
