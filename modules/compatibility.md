# Adding a compatible API to Ziran

Start with one call a real client makes. Identify the upstream version, the
inputs, the observable result and the existing Ziran code that can produce it.
The unit of reuse is a capability. The unit of coverage is a public contract.
For example, [raygui](https://git.waozi.xyz/ziran/raylib/src/branch/master/RAYGUI.md)
uses raylib for drawing. The two APIs have separate entries in
[one package](https://git.waozi.xyz/ziran/raylib/src/branch/master/zx-package.json)
and separate compatibility scores.

## Where the code belongs

| Question | Where to make the change |
| --- | --- |
| What does the caller expect? | The C99 adapter owns public names, signatures, defaults, units, state transitions, resource lifetimes and error timing. Preserve existing callers. |
| Would another API need the same operation? | Search the [module catalog](README.md) and dependency headers. Extend the owning module or extract a shared primitive there. Keep upstream types out of its contract. |
| Does the operation require a platform service? | Put only the platform operation behind an explicit host interface. Keep portable logic in ZX and graphical dependencies optional. |
| Is execution slow across unrelated modules? | Profile the shared ZX compiler or runtime. Keep API names and special cases out of the execution core. |

If a useful operation exists only inside another adapter, move it behind a
shared interface and have both adapters call it. Verify the original caller
as well as the new one. For a speedup, compare equivalent workloads before
and after on the same runner and execution tier. Check output parity first.

Use the [public module repository and pinning workflow](repositories.md).
Register the C entry in `zx-package.json`, publish typed values with
[`zxv_export` in `zx_module_init`](../docs/c99.md#typed-exports-and-generated-bindings)
and generate declarations with `npm run bindings -- modules/NAME`. Verify with
`npm run bindings:check -- modules/NAME`. Exercise the entry through a client
built with `./ziran` on the native and browser runners. Report which frontends
and targets actually ran. A native provider alone cannot establish portability.

## Shared core modules

Language frontends resolve calls to compatibility adapters. Adapters call
shared C99 modules, which use the portable runtime and explicit host services.
Keep this direction acyclic. A shared module must never import its adapters.
For example, both Python `struct` and NumPy use `bytes/ieee754.h` for floating-point
encoding. The adapters own their respective argument checks and errors.

Run `npm run check:core` to check dependency direction, cycles, copied C functions,
client output and performance budgets. The [core measurement guide](../tests/benchmarks/core/README.md)
explains the checks and how to add evidence to the [core directory](../site/core.html).
Keep direct algorithm checks separate from public API coverage totals.

## When to change [coverage](https://ziran-lang.org/coverage)

| Change | Action |
| --- | --- |
| A distinct public compatibility target with a reproducible inventory | Add a suite for the pinned scope. Partial coverage is useful. An inventory alone can show every member as Untested. |
| Another method, overload, error path or frontend for a tracked API | Extend the existing suite. Reuse the member ID when adding cases for the same contract. |
| A new internal primitive, host implementation or optimization | Run the affected consumer suites. List reusable packages in the module catalog. No separate compatibility score is needed. |
| A demo or an API name without a defined scope | Document what works and what is missing. Establish the inventory before publishing a percentage. |

1. **Define the denominator independently of Ziran.** Pin the upstream source,
   version, URL, digest and license. Use stable IDs for the declared surface,
   document exclusions and retain unsupported members. Review inventory changes
   separately from improvements in results.
2. **Name the evidence.** Check export availability against registered C entries.
   For behavior, run equivalent inputs against the reference and Ziran. Compare
   values, state changes, errors or rendered pixels with explicit tolerances.
   A declaration, successful build or demo cannot establish behavior. Binary
   compatibility needs its own ABI evidence.
3. **Use the existing runner.** Follow the [suite instructions](../tests/coverage/README.md)
   and [raylib example](../tests/coverage/raylib/). For a new standard suite,
   register the suite in `tests/coverage/inventory.schema.json`, the runner
   in `tests/coverage/run.ts` and the command in `package.json`. Register the
   suite and its group in `scripts/site_coverage.py`. Include the module and
   shared dependencies in the inputs tracked there.
4. **Refresh from measured results.** Follow the suite's capture, run and update
   steps. Inspect the generated ring, linked counts and Details report. Keep
   Passed, Failing and Untested tied to the inventory. Count a behavior row as
   passed only when all its cases match on every required runner. Leave rows
   without a usable comparison untested. Report failures and missing reference
   data explicitly. A successful measurement command can still report failures.

## Prompts to give an agent

### Implement or extend an API

> Implement [API, version and operations] for [client] using Ziran's
> `modules/compatibility.md`. Trace one call, identify the existing owners and
> reuse their C99 primitives. Keep API-specific semantics in the adapter. Ship
> the registered entry, generated bindings and a runnable client. Verify the
> requested behavior and an existing consumer. Report gaps by operation and target.

### Measure compatibility

> Measure [API and version] on `/coverage`. Check for an existing suite first.
> Pin the public surface independently of implemented exports. Compare [specific
> results and errors] with upstream on [runners]. Refresh the report from that
> run. Give the inventory total, Passed, Failing and Untested counts, exclusions
> and a reproducible failing case if any. Separate export and behavior results.

### Optimize a shared operation

> Profile [workload] through [API A] and [API B]. Locate the shared cost,
> optimize it once in the owning module or general ZX path, and rerun both
> clients. Report equivalent outputs, runner, execution tier and before/after
> timings for each. Keep any API-specific conversions in their adapters.

### Direct2D example assignment

> Follow `modules/compatibility.md` to add Direct2D as a portable C99 module
> and measure its API on https://ziran-lang.org/coverage.
> Pin a Windows SDK version and inventory the declared `d2d1.h` scope. Start
> with an offscreen `BeginDraw` → `FillRectangle` → `EndDraw` client. Inspect
> `modules/raster` and the raylib drawing code before adding any pixel loops.
> Share rectangle filling and clipping where the semantics agree. Keep brush
> conversion, drawing state and [deferred errors](https://learn.microsoft.com/en-us/windows/win32/api/d2d1/nf-d2d1-id2d1rendertarget-enddraw)
> in the adapter. Run the client on native and browser ZX hosts. Compare
> pixels and return codes with Windows Direct2D,
> including `EndDraw` without `BeginDraw`. Record missing comparisons as
> Untested. State the measured subset separately from Windows COM binary
> compatibility or GPU acceleration.
