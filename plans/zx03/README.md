# ZX03 specification

ZX03 is the only portable image format for build, encode, run and package. The
[wire format](image.md) describes typed blocks and their verifier. The compiler
emits the supported instructions and rejects unsupported programs. The
[performance criteria](acceptance.md) track optimization separately.

Use `run` before a source file or project directory for a
one-step direct run. It builds the same verified image in memory and runs
it through the reference executor. On Linux, standalone Python scripts can reuse the linked
image across runs. Direct sibling imports must resolve to regular `.py` files
in the entry directory. Standard library imports can use fixed C99 sources
under `modules/python/` and their local and compiler headers. The compiler
checks the SDK location and the contents of each input, including transitive
imports and nested includes. A quoted include that depends on a missing
local file, a package search, providers or resources require a fresh link.

A Linux build starts one isolated CPython grammar process on the first
syntax cache miss and uses it for all remaining uncached Python sources.
The compiler sends source bytes and file names, never executes the imported
modules in CPython and waits for successful parser shutdown before caching
warning-free trees. The parser does not survive a compilation. Measure
empty-cache and repeat launches separately.
Use a saved image to isolate execution from checkout and compiler startup.

```sh
./ziran run examples/greetings/main.ts
./ziran build examples/greetings/main.ts -o /tmp/greetings.zx
./ziran inspect /tmp/greetings.zx --details
./ziran inspect /tmp/greetings.zx --graph
./ziran run /tmp/greetings.zx
./ziran build /tmp/greetings.zx --target native -o /tmp/greetings
/tmp/greetings
./ziran package /tmp/greetings.zx -o /tmp/greetings-player
/tmp/greetings-player/ziran-run --config /tmp/greetings-player/launch.json
```

### Opt-in loop JIT

On Linux x86-64 with SSE4.1, the direct runner can compile hot numeric loops
in memory. Use `ZIRAN_ZX03_JIT=1 ./ziran run main.py` or
`ZIRAN_ZX03_JIT=profile build/ziran-run app.zx`. Profiling writes compilation
attempts, completed compilations, emitted bytes, compilation time in nanoseconds,
native loop entries and completed iterations to standard error. Function entry
counts still describe the enclosing functions. Leave the variable unset or
set it to `0` for the reference executor. The POSIX runner rejects a JIT request
for an AOT package. AOT requires no permission to generate code at runtime.

The JIT consumes the same scalar plans as AOT. It counts completed iterations
from the first successful batch, excluding iterations that must be replayed.
After 1,024 iterations the next entry can compile the plan.
Each runtime has eight slots, one plan per slot, a maximum of 32 attempts
and one 4 KiB page per compiled slot. A page is written privately and changed
to read and execute before the owning thread can enter it. Replacing a plan,
reloading code or disposing the runtime retires its pages. Generated code
cannot allocate, suspend, invoke callbacks or run beyond a 4,096-iteration batch.

Numeric arithmetic, comparisons, floor operations and two-way branches can
carry up to six numeric values. The JIT keeps them in XMM registers until
batch exit. A linear scan over both arms assigns remaining registers to
intermediate values, spilling excess values to unboxed slots. Hoisted values
remain available across every iteration that uses them. Existing type, method
and field guards run on each entry. Both arms commit simultaneous assignments
only after their last guard. An exit restores either the current header or
the inputs of the last complete iteration for replay, as specified by the shared plan.

Numeric remainder uses `fmod` semantics, separate from floor modulo. The JIT
specializes signed 32-bit inputs with a nonzero divisor and preserves the
sign of a zero result. When a native batch makes no progress after replay,
the scalar plan must complete another 1,024 iterations before the runner
tries the same page again. No recompilation is needed.

A single numeric append can use a private 32 KiB buffer shared by the runtime's
loops. Each batch checks available list capacity and records how many elements
precede its final iteration, even when a filter skips that iteration's write.
A plain dense array iterator can supply one numeric item per iteration. The
runner checks the iterator, backing array and output aliasing at entry. The
loop checks the end pointer and item tag before each read. A rejected item
remains available to the ordinary iterator, and replay restores the cursor
along with the carried values.

The shared optimizer can unroll one short inner loop inside a numeric outer
loop. It accepts up to 16 inner iterations within the 96-step plan limit.
AOT unrolls constant bounds. Direct execution can also predict a bound from
the current frame and checks every comparison, including the final exit. A changed
bound or a failed arithmetic guard leaves the incomplete outer iteration for
ordinary execution. The batch limit includes inner backedges. The JIT profile
counts completed outer iterations for a combined plan.

For runtime bounds and larger bodies, AOT can emit both numeric loops in
one batch. The inner loop must have one exit to the instruction after its
backedge, with no externally visible writes. The compiler keeps the inner
values private until that exit. The two loops share a budget of 4,096
backedges. A failed guard or an exhausted budget inside a row discards the
partial results and resumes at an outer header, preserving any required
last-iteration replay.

For repeated Lua table traversals, the direct executor checks the inner
bounds in private registers. They must be independent of the outer counter.
The inner loop can only add numeric fields into distinct destination fields
of each row. No destination can supply an increment. Validate all rows and
fields before the first write, preserve each addition even for shared rows,
and leave the last outer iteration for ordinary execution. Changed bounds,
metatables or overlapping updates prevent grouping the traversals.

An iterator can also supply string or numeric keys for updates to one
plain dictionary, or numeric indices for updates to another dense array.
Each batch reuses the append buffer for addresses of existing numeric slots.
Reads of the same key see the latest value, including earlier writes in the
batch. A missing key, an unsupported type or a custom lookup ends the prefix.
The compiler excludes writes to the input array and reads from a different
container. The loop saves the final overwritten number alongside the cursor
for replay. Repeated arithmetic exits reduce how far the next batch looks
ahead. Include compilation time when reporting JIT runs.

### Image and execution support

The ZX03 writer uses the shared frontend linker. It encodes reachable
blocks, typed block parameters, local SSA definitions, mutable cells, resources,
provider imports and signatures. It reopens and verifies the image before writing.
The reader expands the graph into the shared execution IR. Inspection includes
the image digest, block count, value count and resource offsets. Byte offsets
refer to the portable image. Instruction counts refer to decoded operations.

`ziran inspect IMAGE.zx --graph` includes `--details` and adds the verified
portable graph before runtime lowering. Use `-` to read the image from stdin.
The command rejects corrupt images and source files. It does not execute
initializers or load providers. The `graph` object uses zero-based array indices
for the text and byte pools, signatures, imports, modules, resources, functions,
blocks and instructions. Byte entries give payload offsets and lengths. Each
instruction includes its byte offset, numeric opcode, mnemonic, result type and
original operand words. Parameters and non-void results carry function-local
SSA IDs. Branch edges list the true path first. `line` and `lua.scope` retain
line markers where present.

For each exported slot, `writes` identifies the assignment sites in the image.
A `body` or `import` identifies a closure or host binding assigned there. A
`fromGlobal` record identifies a source slot, including private C99 callbacks.
The inspector follows one such slot when exactly one instruction writes it.
Conditional writes, subsequent mutation or indirect values can change what a
caller observes. The report makes no prediction about which sites execute.

The loader checks both sides of each branch and every loop backedge against
its target’s parameter count and types. Jump arguments move simultaneously,
including swaps. A definition may be used directly in every block it dominates,
regardless of serialization order. The loader checks these uses against the
control-flow graph. Scope exits keep outgoing arguments and live shared
values while clearing the remaining temporary roots. The compiler sends
short-lived temporary values as `dyn` arguments. It reuses the current SSA
value and its numeric type proof for a private local when every read follows
an assignment in the same block or all assignments occur in the first block
before any later block reads the local. Reads preceding the first assignment,
other values carried across branches, captures and debugger-visible bindings
retain their cells. Lua source lines,
function ranges, local bindings and upvalue names survive decoding.

The writer keeps numeric literals and proven arithmetic results as `f64`
when only typed operations use a temporary in the same block. It emits a
`box` on the first dynamic read and reuses it on subsequent reads. Values
that must survive a branch or enter a cell retain a dominating definition.
This reduces the size of the portable graph. The current reference reader
already represents a `box` as an alias of its input register.

The writer preserves proven `f64` negation, truncating remainder and numeric
comparisons. A branch that immediately consumes a private comparison can
use its `bool` result directly. The reader also accepts boolean equality,
inequality and `not`. Lua and Python floor modulo retain their own semantics,
including for negative operands.

The verifier, interpreter, generated C and browser runners accept `i32`
constants, parameters, block edges and direct calls. Integer arithmetic,
shifts, comparisons and conversions to and from `f64` follow the
[wire rules](image.md#numeric-and-memory-rules). The runtime carries the
unsigned bit pattern in an exact Number payload. Dynamic callers must pass
an integer from 0 through 4294967295. A signed interpretation requires a
signed operation. The verifier distinguishes `i32` from `f64` throughout
the graph even though both use the same runtime payload.

Direct image runs use the reference interpreter. Both execution tiers specialize
numeric loops, including compatible conditional branches, and small numeric
functions with exact positional arguments. When a numeric function cannot
publish its argument array or call user code, its wrapper passes the original
values directly. The generated library supplies a separate numeric entry and
the reference executor uses the same validated arithmetic plan. This includes
comparison branches with numeric early returns. Self calls can stay inside the
arithmetic code when the live global still resolves to that function and its
calling convention. This region has a separate depth limit and respects the
remaining VM stack depth. A guard miss enters ordinary binding with the
original values. Profiling counts entries from the VM into this region once,
including when the generated arithmetic recurses internally.

Native code can keep bitwise operations and shifts inside numeric functions.
It checks the declared arity, all typed parameters and the dynamic inputs
that the numeric path reads. An unused receiver can have any dynamic type.
For a proven Number, `Number(x)` preserves the value and `typeof x` produces
`"number"`. This lets the compiler eliminate the BigInt branch of a numeric
increment. Other input types keep their ordinary conversion and update rules.

Direct execution keeps up to eight successful loop plans per runtime. A plan
contains instruction and binding IDs. Each entry checks the current arguments,
cells, iterators and callees again. A collision replaces a plan only after a
new batch succeeds. Browser preview clears these plans before recycling Lua
function IDs. The cache is private to the runner and never serialized.

A numeric loop can inline up to four distinct global functions. Repeated
calls to the same slot share one identity check per batch. When several
bodies have the same arity, the AOT compiler can follow a module assignment
through its closure factory to choose a candidate. The live wrapper, body
and captures must still match before the loop performs any work.

A bound method with exact numeric arguments can keep up to four of its own
numeric fields in scalars. Reads see any earlier writes in the same call.
Both tiers check the live receiver capture, the argument array's prepend
operation and each distinct data property before executing the arithmetic.
A loop can inline up to four methods, including calls with no explicit
arguments. When several bodies have the same arity, the compiler uses the
property name and closure factory to predict the target. Each batch checks
the actual method wrapper, target body, class marker and bound receiver.
A replaced method or a method borrowed from another object uses normal
dispatch. A failed arithmetic guard leaves all fields unchanged
until ordinary execution reaches the corresponding write. Numeric helper
calls can consume method results and supply arguments within the same loop.
Both tiers can replace a cached plan when a live method changes. If a compiled
loop misses its entry guards, the first miss and every 64th subsequent miss
in that activation can build a new plan from live bindings. The runner maps
native slots and C locals back to the image's register order for that batch.
A successful batch resets the counter. The compiled loop retains its original
fast path and the plan cache holds no references to application objects.

For direct uses of Python's built-in `range`, the frontend evaluates fixed
positional bounds once in order. Numeric loops and eager comprehensions use
these values directly, with a separate induction variable. The outermost
iterable of a generator expression still validates immediately. Shadowed
names, spread arguments and ordinary range values retain normal call semantics.
List comprehensions use the same guarded append as explicit list loops.
A generator passed as the sole argument to the built-in `sum`, `any`, `all`,
`list`, `tuple` or `set` can feed that consumer inside one loop. Short-circuit
consumers exit at the deciding element. A generator stored in a variable or
passed to a user function keeps its independent suspended state.

Both tiers concatenate and repeat plain dense lists with a single allocation.
They copy references, so a repeated nested list keeps its identity. Repetition
doubles the filled prefix until the requested length is reached. Sparse lists,
tuples, custom methods and inherited hooks retain ordinary dispatch.

Both tiers move invariant arithmetic, constants and fixed branch decisions to
batch entry. In a read-only loop this also includes validated lengths and
subscripts whose inputs stay fixed. A possible store through any alias keeps
those reads in the loop. Only the selected arm of a changing branch executes.
A conditional update can preserve the previous accumulator on the skipped
arm. A filtered append defers the last item until the next iteration passes
its guards. Either arm can commit that item. The planner checks both arms
for reads through aliases and proves that one-sided scratch assignments are
dead along every path from the next loop header, including exits.
A failed entry check resumes with the original inputs. Python lengths count
Unicode code points, while JavaScript retains UTF-16 length and Lua byte
strings retain their byte lengths.

For a Lua search such as `state.cells[i] == target`, resolve the field
once per batch when the receiver and nested array are plain tables. Infer
the field type from its uses. A write still requires a numeric field. Scan
only present numeric entries and resume the original path at a hole, a type
change or a match. This preserves the assignment and effects before `break`.

For straight numeric loops, the planner follows control flow through the
loop exit and enclosing loops. If every changed register outside the carried
numbers is overwritten before its next read, a batch can commit all completed
iterations. Generated code enters that batch at the loop header. The direct
executor can reuse the last successful plan when it reaches the same header
again. A guard failure resumes with the inputs of the first unfinished
iteration. A live temporary, an unknown operation or an edge outside the
256-instruction analysis window keeps the final iteration replay.

The planner reserves module variables before tracing either arm of a loop.
Module variables and captured cells share 16 extra slots. A top-level sum
can therefore use the same numeric loop as a function-local sum.

The portable executor can evaluate a short arithmetic expression over 32
range or list items at a time. It dispatches each independent operation
once per group, including guarded shifts, bitwise operations and numeric
conversions. Up to four stable numeric inputs can supply a stride, factor,
bound or filter. When the counter and stride are exact integers and the
entire batch fits, one bounds check covers all the counter advances.
A filter may skip an update but must advance the same input. List writes
use existing capacity and leave the final item for replay, including at a
resize. Floating-point updates retain their order and intermediate range
checks. For a wide integer total, the executor combines each group's exact
increments in a signed 64-bit subtotal and records the total just before
the last iteration for replay. A failed arithmetic guard discards the
uncommitted group. On x86-64 with AVX, full groups use four lanes for
independent guarded additions, subtractions, multiplications, divisions,
floor divisions and floor remainders. Partial groups and other CPUs use
the scalar operations. No executable memory is required.

When the planner unrolls a short inner loop, the portable executor can
also group independent terms from up to 16 guarded updates of one total.
Each term must be independent of every partial total. Only the next add
or subtract can read a partial result. A subtraction must keep the total
on the left. The executor applies the updates in outer then inner loop
order and checks each result before committing the group. If a result
widens, execution resumes at the first uncommitted outer iteration.

Plain floating-point sums and differences use the same groups for
independent terms, including truncating remainder. The accumulator keeps
its original operand order and rounding, even above the exact integer
range. Only guarded integer updates can request widening. A numeric branch
converts zero and NaN to false. Lua truth tests stay separate. A Lua scope
marker alone does not identify an iterator, so numeric `while` loops can
also enter the shared planner.

For one isolated integer sum or difference, the direct executor and generated
C99 can continue after the total leaves the exact 53-bit range. Both arms
must leave the total unobserved except for the update. A starting magnitude
of up to 96 bits and up to 4,096 exact 53-bit increments fit in two 64-bit
words. Each batch creates at most one integer object for its result.
Filtered iterations advance the restart point even when they add nothing.
A fractional term or failed guard stops the batch before that term takes
effect. For eligible loops the optional x86-64 JIT emits a second entry
on the same page when space permits. This entry adds the sign-extended
increment with carry and saves the last increment for replay. Both entries
share the same guards, iteration threshold and page lifetime.

Within a numeric loop both tiers can keep the elements of short, temporary
lists in scalar values. Constant, in-bounds reads and local aliases use those
values directly. The final iteration reconstructs the live lists and their
shared identities. Escaping lists and unproven indices keep ordinary access.
Numeric list loops can batch up to 4,096 items, including calculations with
several captured accumulators. The runtime checks iterator identity, array
layout and cell identity. The cursor and accumulators resume at the last
complete iteration, so the normal loop restores the final binding and handles
exhaustion, exceptions and type changes. A single numeric
append can run in a batch when the loop cannot read back the output list.
A loop over a dense list can call guarded numeric helpers and append to an
independent list. Both tiers check that the iterator and output refer to
different lists before reading the first item of each batch. A filter may
skip a write or reduction after a shared iterator step. The entry checks
cover functions and captured variables used on either arm. Both arms advance
the same cursor, including an early `continue` to the loop header.

The shared loop planner can keep one private whitespace split per iteration
in temporary storage. Up to eight fields in 256 UTF-16 units can feed
indexed reads, dictionary lookups and decimal conversions without allocating
an array. A case change requires ASCII. Field addresses are valid only for
that iteration, so the dictionary cannot cache them across rows. A live list
is reconstructed on replay. An escaping list, an invalid index or a conversion
requiring general Python semantics keeps the ordinary operation. Signed numeric
literals need no dynamic method lookup and retain the sign of floating zero.

A loop that reads a fixed decimal field and optionally updates a dictionary
by another fixed field can combine those reads with the iterator step.
The reference executor, AOT and JIT reuse parsed values for identical input
strings within one batch. The batch can remember 16 parsed rows and 32
map lookups in groups of four. Colliding inputs can share a group. Each
lookup checks both map and key identity, retains only the entry address
and reads the current value on every iteration. The JIT prepares a
bounded prefix in C and performs the numeric loop and writes in native code.
A missing key or invalid field stops the prefix before that row. The ordinary
loop then performs the insertion or raises the exception in source order.

Numeric indices can address a plain list, a dictionary or a dense Lua table.
Each iteration can read through aliases before its single write. It commits
the write after all guards succeed. A dictionary can accept a new key when
its current index and storage have room. Sequential integer keys use the
insertion array directly until a different key requires a hash index.
A dictionary lookup can use a computed number or a string or number pulled
from a dense list. Direct subscripts can feed the next subscript or a length
operation. A missing key ends the batch before that read, preserving the
language exception. An explicit numeric default applies only to a missing key.
A loop that counts items can update a numeric entry and advance the iterator
in the same batch. The final update and cursor position are restored together
before replay. An unseen string key goes through the ordinary insert. The
interpreter periodically retries declined loops after the inputs change.
No allocation or callback can intervene during the batch. The executor undoes
only the last completed write before reconstructing that iteration, so an
exception in the next iteration observes every earlier write exactly once.
Loops can keep numeric values from dictionaries, ordinary object properties
and Lua tables in scalars. Literal keys are resolved at batch entry. A Map
lookup with an explicit numeric default can use a private scalar for a missing
key without inserting it. Other missing fields, property descriptors, Lua
metatables or two paths to one slot keep ordinary lookup and assignment.
An indexed length can consume its element directly when its type and layout
are known. Both tiers check live operand types,
array layouts and relevant Lua library identities before eliding work. The
[guard selectors](image.md) cover arithmetic, comparisons, truth, list and map
access, assignment, append and positional binding. Dynamic calls, user-defined
operations and changes of type still follow language semantics. Linux runners
check provider layouts and resolve the native and service imports required on
that platform before initialization.

Both the interpreter and generated C can scan numbers in a Lua table held
in a fixed field, such as `board.cells[i]`. A search can skip the branch
that handles a match. The first match resumes ordinary execution to apply
its effects. A read-only scan that tests `not rules.test(value)` can also
reuse a boolean from the live closure's scalar cache. Each batch checks the
closure and its captured numeric fields. Each hit must match an exact byte
key. Each of the 256 possible inputs has a separate boolean result. Numeric
answers use 32 tagged slots. A change to a captured number clears both sets
of answers. The native binder compares these layouts before loading AOT code.
Missing entries, changed rules, other input types and debug hooks keep
ordinary Lua calls. A long skipped branch can span up to 256 instructions
between loop header and backedge. The plan still emits at most 96 steps.

The C emitter can run a small Lua byte reader without setting up a VM frame.
It follows forward branches, reads current closure cells and raw table fields,
and checks the native identity and arguments of `string.byte` or `string.sub`.
A reader can pass a byte to a one-argument decoder when the live closure
has a cached scalar result for that byte and its captured fields still match.
The emitter considers the complete read before optimizing a numeric prefix
such as an early bounds check. A substring can allocate only on the way out.
A capture write must be the last action before an empty return. Until then
all intermediate values stay private. A failed guard can restart at entry
without repeating a callback or write. Debug hooks, pending collection and
the depth limit use a normal frame.

Short Lua predicates can combine comparisons and calls to cached leaves in
one native path. Each call checks the current function and its inputs only
when the branch reaches it. This preserves short-circuit evaluation when a
function is replaced or a field must be resolved through a metatable.

A native function may register a second entry for calls that consume only
its first result. The dispatcher chooses by live function identity and the
caller's result flags. Lua `string.find` can return the first position and
`string.byte` can read a single byte without allocating a result pack.
Multiple assignment, tail calls and debug hooks keep ordinary dispatch.
The native entry layout has changed. Rebuild providers and AOT libraries
with the runner. The portable image bytes are unchanged.

When Lua fills a fresh table with one-byte slices and returns the concatenation,
both tiers can keep up to 64 bytes in a private buffer. Native packages compile
the loop branches directly. A missing raw field, changed library function,
non-byte slice, sparse result or observable debug hook retains the ordinary
Lua operations. No speculative store can reach a table owned by the caller.

The loader verifies direct calls against the complete target signature, including
forward references. Targets must be synchronous and have fixed arguments and
no captures. The compiler emits direct calls for single-use closures called
immediately with proven argument types. Linked getter and setter calls still
reduce to a single access to the owning module’s global slot.

Full file and column metadata, portable provider signatures,
frontend lowering to `i32`, other integer widths, pointer operations,
profile-guided AOT, wider JIT coverage and the deployment gates remain open.

The native runtime shares one payload slot between a double and a heap
pointer. The tag identifies the active member, including boxed locals and
internal scalar sentinels. A value occupies 16 bytes on Linux x86-64. This
layout is private to the host and does not affect the portable image.
Rebuild native providers, the graphical host and generated code together
with the runner. Linux validates the layout before passing runtime values to
any of these libraries. Services that exchange only UTF-8 buffers keep their
existing interface.

On Linux, packaging a linked ZX03 image preserves its exact bytes and compiles
all linked functions into `program.so`. The generated table carries the image
SHA-256. The packaged runner checks that digest, the binding ABI version,
runtime layouts and function count before registering providers or
starting the application. A missing library or mismatched image fails the
launch. Rebuild earlier experimental libraries for the version 2 binder. Keep the runner, code, image and configuration together. To rebuild
just the native library for a compatible Linux runner and its providers, use
`./ziran build /tmp/greetings.zx --target aot -o /tmp/program.so`. The runner
still executes code constructed dynamically after startup through the language
runtime. Measure reference interpreter runs separately from packaged AOT runs.

Linux reuses a verified `program.so` from the user’s private native cache for
repeat builds with the default compiler. The key covers the emitted source and
bindings, image and training digests, target macros, compiler, flags and runtime
headers. The driver validates the library checksum under a per-key lock and
publishes a separate copy. Set `ZIRAN_ZX03_AOT_CACHE=0` to measure a fresh
compile. Custom compiler commands and include or library overrides bypass reuse.

### Attributing cost to a module

```sh
ZIRAN_MODULE_PROFILE=/tmp/modules.tsv ./ziran run examples/greetings/main.ts
python3 tools/module-profile.py /tmp/modules.tsv --by operation --sort cpu
ZIRAN_MODULE_PROFILE=/tmp/aot.tsv /tmp/greetings-player/ziran-run \
  --config /tmp/greetings-player/launch.json
python3 tools/module-profile.py /tmp/aot.tsv --sort wall
```

The POSIX runner records up to 65,536 function entries on the root runtime’s
owning thread. Each row identifies the module, function ID and execution tier.
Times are in nanoseconds in the file and microseconds in the report. A call’s
inclusive duration includes its children. Self totals exclude those children
and time suspended in another coroutine. Off-CPU time estimates elapsed time
minus thread CPU time. It includes scheduler delays. Object and byte counts
use the heap profiler’s accounting. A dash means a counter is unavailable.
The footer reports dropped entries and incomplete calls. After the cap, work
inside omitted calls is charged to the nearest recorded caller. Native providers
and loops inside a function are included in its time. Use an uninstrumented run
for performance comparisons and a separate training file for code generation.

### Profile-guided Linux AOT

Train an ordinary AOT package on a representative run, then rebuild from the
same image. Use a fresh profile path and check the training process exited
successfully. Keep training separate from measured launches.

```sh
ZIRAN_ZX03_TRAIN=/tmp/greetings.tsv /tmp/greetings-player/ziran-run \
  --config /tmp/greetings-player/launch.json
ZIRAN_ZX03_PROFILE=/tmp/greetings.tsv ./ziran package /tmp/greetings.zx \
  -o /tmp/greetings-guided
/tmp/greetings-guided/ziran-run --config /tmp/greetings-guided/launch.json
```

The compiler verifies the image digest, runtime layout, binder revision and
one entry count per linked function. Within each translation unit it emits
functions with at least 1,024 entries first, then other observed functions,
then unobserved functions. All remain callable at their original indices.
The guided build uses `-O2` and marks hot and cold functions below the large
function limit. Ordinary AOT uses `-O1`. The library exports the training file
SHA-256 as `zx_aot_profile_sha256`. These counts describe function entries
only. A long loop in a function called once can dominate execution time.
Report code size, build cost and measured run time separately for both modes.

| Read | Question it settles |
| --- | --- |
| This document | Which code goes through ZX, what gets optimized and how execution stays correct |
| [Image and instruction set](image.md) | Which bytes, types, operations and control flow a producer may emit and a loader must accept |
| [Delivery and acceptance](acceptance.md) | What to implement first, which behavior must match and how to judge the Linux Shovey 2× goal |

## The contract

1. **One program.** All supported source frontends emit the same typed, portable ZX program. A saved image alone, with its declared provider interfaces, contains everything required to optimize the program again on another architecture. No source parser, original compiler process or source-language runtime is needed.
2. **One implementation of reusable logic.** Every reusable module under `modules/` is written in portable C99 and compiled into ZX, including computation inside framework and UI modules. Applications keep their chosen languages. A C99 source file compiled straight into a player cannot count as portable module coverage.
3. **One optimizing compiler.** The reference executor, ahead-of-time (AOT) builds, just-in-time (JIT) specialization and WebAssembly builds consume the same verified operations. A frontend owns source semantics. It never owns a second optimizer or execution engine.
4. **Observable behavior survives optimization.** Preserve results, identities, errors, callbacks, suspension, I/O order, resource contents and released data formats. A failed assumption continues at the exact semantic operation in the same ZX execution. No hidden change of program, engine or target.
5. **Two independent verdicts.** Prove the implementation conforms. Separately measure the production player running Shovey against stock LÖVE with LuaJIT from launch to exit. The target is `2 × median(Ziran milliseconds) ≤ median(LÖVE milliseconds)` on equivalent runs. A compiler milestone cannot close the performance goal.

## Measuring compiled code

The [runtime](../../docs/architecture.md) can interpret a verified image or
translate its functions to C through `zx2c`. A compiled host may still dispatch
interpreted instructions. Even a compiled function may need to check tags,
probe tables or call user code on each iteration. Use execution profiles to
identify which application and module functions ran as native code, then
measure the complete application against its reference.

## Ownership and execution

```text
TS, TSX, JavaScript     Lua     C99 apps and modules     Java subset
         \               |                |                  /
          typed lowering and explicit language operations
                              |
                link, verify, serialize ZX03
                              |
               reopen and verify the same program
                  /                         \
       reference execution            shared optimizer
                                     /       |        \
                              native AOT   Wasm AOT   adaptive JIT
                                     \       |        /
                           common runtime and host ABI
```

- **Frontends** resolve names, evaluation order, coercion, overloads, exceptions, closures and initialization. Emit typed arithmetic where proven. Keep observable dynamic operations explicit. A TypeScript annotation alone cannot prove the tag of an external value. Each frontend must build, save, reopen and execute through the same loader.
- **Modules** keep the C entry, `zx_module_init`, `zxv_export`, dependency headers, package locks and generated editor declarations described in [C99](../../docs/c99.md). Initializers bind the same typed exports in every target. Link bodies and resources once per resolved module identity. A consumer in any language sees that same instance. Framework adapters express framework semantics using these modules.
- **Hosts** implement explicit external capabilities, for example submitting GPU commands, receiving OS events, writing a file or opening an audio device. Parsing JSON, rebuilding a board, encoding a checkpoint, layout and simulation stay in ZX. A platform provider must identify the external operation it needs. Inventory existing `native.json` bindings and separate migration debt from actual capabilities. Unresolved imports fail before initialization with the module, capability and signature.
- **Runtime** owns allocation, collection, value semantics, dispatch, effects, exceptions and scheduling. Keep the compiler and runtime in C, using the repository toolchain. Keep the core headless. A language-specific operation may require a runtime primitive such as Lua metamethod lookup. It cannot dispatch a source program to LuaJIT, a JVM or a browser JavaScript engine.

### Provider ABI

Resolve a provider against the image import tuple before any initializer. A
provider receives the current execution context, the resolved operation, a
borrowed array of typed arguments and one result slot. It reports success with
the declared result, a raised ZX value or a suspended continuation. Only an
operation declared suspendable by its versioned provider contract may suspend.
The continuation completes once on its owning runtime. Propagate cancellation
and errors through the same cleanup and handler chain as a ZX call.

Marshal through generated C adapters for Linux, Android, Windows and browser
Wasm. Keep machine calling conventions private to those adapters. Never export
an internal tagged slot layout as a stable binary interface. A host may retain
an argument only by acquiring a rooted handle or making an explicit copy.
Release retained handles exactly once. Reentrant calls enter a fresh rooted
frame on the owning runtime. Preserve object aliasing across the call and
validate returned types before exposing them to compiled code. Keep existing
[embedding clients](../../docs/embedding.md) on their declared ABI until a
matching adapter is available.

### Language behavior at the boundary

| Input | Preserve through all tiers |
| --- | --- |
| [Lua](../../docs/lua.md) | Binary64 numbers, byte strings including embedded zeros, only nil and false as false, 1-based array portion, nil deletion, raw access versus metamethods, multiple returns including trailing nil, tail calls, varargs, open and closed upvalues, protected calls and coroutine state |
| [JS, TS and TSX](../../docs/typescript.md) | Binary64 including negative zero and NaN, distinct null and undefined, UTF-16 code units including unpaired surrogates, property order, holes, prototype lookup, accessors, receiver binding, observable conversions, exceptions and the supported async ordering. TSX constructs ordinary ZX values and uses the shared UI module |
| [C99](../../docs/c99.md) | Integer promotions and widths, exact 64-bit arithmetic, 32-bit `int`, `size_t` and `ptrdiff_t`, 64-bit `long` and `long long`, block plus offset addresses, little-endian storage, by-value struct copies, bit-field layout, static initialization, closures for function pointers and active-frame nonlocal jumps |
| [Java subset](../../docs/java.md) | Supported overload resolution, signed wrapping integers, per-operation float rounding, object identity, null and array checks, class initialization and exception order. Reject unsupported constructs explicitly |

Use the existing supported language profiles. This proposal does not expand
source-language coverage by implication. Conversions happen at explicit typed
boundaries. A module receiving a dynamic argument checks it before unboxing.
Text conversion must specify encoding and invalid-input behavior. A byte string
must never silently pass through a UTF-8 decoder. Keep C pointers, managed
references and provider handles distinct even when their machine widths match.

## Ten compiler and runtime requirements

### 1. Compile the actual packaged program

Start with whole-program AOT. Generate code from a reopened, verified image,
including reusable module bodies. The existing C emitter is a useful first
backend if it emits typed expressions and direct calls from the shared optimizer.
Keep standalone `zx2c` and driver emission consistent. The production packager
must bind the compiled entries before initialization and report what ran.
A binary containing only an interpreter and an embedded image is classified as
interpreted. Count dynamically loaded modules separately.

Target Linux x86-64 first, then AArch64 including Android, desktop platform ABIs
and browser Wasm. On the web compile program operations into Wasm functions.
Identify a Wasm interpreter running image data separately. AOT must work where
executable memory generation is forbidden. A request for an unsupported mode
fails explicitly. No JIT permission is necessary for AOT.

### 2. Preserve typed data flow through linking

Use static single assignment (SSA). Each computed value has one definition and
one type. Basic blocks take typed parameters for values merged at branches and
loop headers. Mutable globals, captured cells, memory and host state remain
explicit. Validate dominance and edge types on load. Retain constant identity,
signedness through the operation, exact storage widths, signatures, module IDs
and source locations. Recompute control flow, loop structure, alias information,
effects and ranges after loading. Never trust optimizer hints as proofs.

Run reachability, constant propagation, branch folding, common subexpression
elimination, range analysis, loop-invariant motion, bounds elimination and dead
code removal to a bounded fixed point. An operation that can throw, observe
mutation, run user code or allocate observable identity needs an effect proof
before motion or deletion. Preserve the first error and the order of visible
side effects. Verify the graph again after transformations in verification builds.

### 3. Keep primitives unboxed

Operate on machine integers, floats, predicates and checked address components
inside typed regions. Pass them directly between compatible functions. Use a
tagged value at genuinely dynamic boundaries. The proposed common 64-bit target
uses an eight-byte dynamic slot with immediate numbers and tagged handles for
references and other values. Reserve a disjoint NaN space, canonicalize numeric
NaNs only where allowed and preserve observable float bits in raw memory.
Keep exact 64-bit integers outside the double representation. Index references
through a managed handle table where needed. Never truncate pointers into tags.
This layout is runtime-private and must be measured against the current layout.

### 4. Specialize dynamic operations safely

Distinguish a proof from an observation. For observed numbers, receiver layouts
or stable callees, guard the actual tag, identity or dependency epoch at the
point of use. The success edge uses the typed operation. The miss edge executes
the specified dynamic operation once or resumes the same ZX frame at that
operation. Guards cannot skip earlier reads or duplicate conversions. Record
misses, reasons and time spent specializing. Do not emit a different optimizer
for each source language.

### 5. Specialize field, table and array access

Use immutable shape identifiers for layouts, dense storage for occupied integer
ranges and a dictionary representation for sparse or unstable keys. Keep Lua
and JS lookup rules separate. Cache by image, function, instruction and observed
receiver dependencies. A monomorphic site knows one layout and slot. A small
polymorphic site holds a bounded list. A megamorphic site performs the ordinary
lookup without growing the list. Store caches outside the image.

Guard own-slot presence, key equality, array extent, storage kind and any relied-on
prototype or metatable chain. Deletion, nil assignment, descriptor changes,
rehashing, resizing, proxy behavior, metamethod changes and provider reentry can
invalidate assumptions. Cache slots or stable handles, never stale addresses.
A negative lookup must prove absence over every consulted object. Do not cache
the result of an accessor or bypass a required call.

### 6. Remove avoidable calls and allocations

Resolve direct calls across module boundaries after export binding is proven
stable. Inline small hot functions under explicit depth, recursion and code-size
budgets. Retain logical call frames for errors and debugging. Preserve receiver,
argument evaluation, missing arguments, return count and tail-call semantics.
Use escape analysis to replace local records, tuples and scratch arrays with
scalars. A value escapes when stored into visible state, passed to an unknown
callee, captured, suspended or exposed to identity-sensitive operations. Before
such a boundary, materialize each virtual object once and preserve aliasing and
cycles. Elided allocations must still obey observable finalization rules.

### 7. Generate efficient target code

Lower to target operations with a calling convention, liveness and explicit
safepoints. Split critical edges, resolve parallel copies without clobbering
cycles and allocate integer and floating registers separately. Start with
linear scan for a direct emitter. A C or Wasm toolchain may own physical register
allocation. Inspect spills and helper calls in the final output. Honor platform
stack alignment, callee saves, exception unwinding and call clobbers. Keep live
roots discoverable across calls. Record text size, build time, spill counts
where available and disassembly of representative hot loops.

### 8. Adapt using measured execution

After AOT is correct, collect saturating call, loop-backedge, tag, shape and
callee counters. Bind profiles to an exact image and runtime ABI. A profile
may order code and suggest guards. It cannot change semantics. Reuse the same
passes for profile-guided AOT and optional runtime recompilation. Compile only
when projected savings justify compilation cost and code memory. Expose the
thresholds, compilation budget and maximum versions per site. Throttle unstable
sites and retire redundant versions once no active frames reference them.

At a loop header, on-stack replacement transfers the live block parameters,
locals, exception chain and pending results to a matching compiled entry. On a
guard exit reconstruct the state described below. Install code atomically at a
safepoint. Reclaim it after active frames and callbacks release it. Enforce the
host's code-generation policy. Never keep writable and executable mappings of
the same code active together. Runtime compilation time counts in game timing.

### 9. Make allocation and collection predictable

Use a bump-allocated young generation and a traced old generation. Promote
survivors by measured age and size. Start with precise, stop-the-world minor
collections and a bounded incremental old-generation mark and sweep. A write
barrier records old-to-young edges and preserves the incremental marking
invariant. Cover bulk copies, cells, tables, globals, host callbacks and JIT
stores. Scan suspended frames, virtual objects, module state, handles and code
constants. Respect weak references and the language's finalizer ordering.

Keep borrowed pointers valid only within their documented lifetime. Use a
rooted handle, a pin or a copy across collection, host reentry and suspension.
Portable C allocations keep their explicit `free` and `realloc` semantics.
Account for external bytes. Measure allocated bytes per frame, peak RSS, live
bytes after major collection, promotion, barrier cost and pause distributions.
Stress collection at every safepoint before enabling movement in production.

### 10. Optimize bulk work where the profile warrants it

Recognize typed contiguous loops and bulk operations in the common optimizer.
Require proofs of bounds, overlap, alignment, ordering and numeric equivalence.
Generate scalar, SIMD or measured assembly sequences for the selected target.
For example, a byte scan can use vector comparisons with a bounded scalar tail.
Preserve first-match position, NaN and signed-zero behavior. Test lengths around
vector boundaries and page ends. CPU-specific implementations belong to the
backend. Keep the portable C99 algorithm in the module. Publish a matched
before/after profile and end-to-end impact before retaining extra complexity.

## Correctness at tier boundaries

Each executable version maps native PCs or Wasm offsets to image digest,
function, block and instruction. At each allocation, call, poll, suspension and
possible deoptimization, record live reference locations and derived bases.
A deoptimization map additionally gives the logical inline stack, return PCs,
locals, SSA values, closure cells, arguments, pending multiple results, handlers,
source positions and recipes for virtual objects. Roots in registers, spills,
constants and handles must agree with the collector. Debug stripping cannot
remove maps required for correctness.

A guard before an effect resumes **before** that operation. A completed effect
resumes **after** it with the saved result. A throwing operation enters its
handler once. Forbid speculative motion across a resumable call unless both
states can be reconstructed. Restore all aliases before resuming a coroutine,
nonlocal jump or callback. Unsupported reconstruction is a reason to reject the
optimization. It must never silently change execution mode for the package.

### Worked example

For `sum = sum + row.x` in a Lua loop, first evaluate `row.x` with the correct
lookup semantics. If `row` has a stable own slot, a shape guard permits one
load. Check both operands are numbers, then use a binary64 addition. Keep the
accumulator in a floating register through the loop backedge when proven safe.
A changed metatable or a missing slot takes the full lookup. If that lookup
called `__index` and returned a string, the arithmetic guard must preserve the
returned string and resume at addition. Repeating `__index` could write a file
twice. A typed C99 loop with the same numeric operation uses that very same
addition without either dynamic guard.

## Linking, deployment and identity

The immutable image is the portable artifact. Resolve every import and verify
all signatures before executing any initializer. Allocate global and export
slots before initialization. Run dependencies once in the specified linked
order. Cycles share allocated slots and honor language-specific uninitialized
reads. A failed initializer fails the load with its original error. Reentrant
loads cannot run an initializer twice. Linker resolution must preserve the
identity of imported objects, functions and captured cells.

An AOT artifact binds the image SHA-256, format revision, compiler and optimizer
build IDs, target triple, CPU features, runtime and provider ABIs, code-generation
options and profile digest. Cache keys include all these fields. Verify them
before binding. Reject missing or mismatched required code with a diagnostic.
Never run an older artifact or silently select another tier. Publish cache
entries atomically. Keep process-specific addresses, profiles, caches, generated
code, GC metadata and speculative guards outside portable bytes. Preserve the
complete image for redistribution and independent recompilation.

The [delivery contract](acceptance.md) defines migration, failure cases,
observability and the independent application performance decision.
