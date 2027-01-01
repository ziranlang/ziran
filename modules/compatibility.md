# Adding a Ziran module

Start with a real call. Describe the input, expected value or error, and a second
caller that could use the same operation. Then find the code that should own it.
Use this guide for new SDK packages, entries and compatibility features.

## 1. Research existing C99 code before implementing

1. Look up the operation in the [core directory](https://ziran.run/core)
   and [SDK catalog](README.md). Inspect the actual headers, C sources, manifests
   and callers. Run `python3 tools/core_modules.py` to see direct consumers.
   Search for the underlying operation as well as the upstream API name.
2. Check the upstream implementation and established C libraries. Compare the
   exact behavior, license, attribution, dependency cost, bounded memory use,
   portability to ZX and support on the intended hosts. Check error paths and
   available test vectors. A system library can provide host I/O but cannot
   replace a portable algorithm on other targets.
3. Record the sources and versions you checked, their licenses, which code you
   will reuse and the remaining gap in the change description. Prefer calling
   an existing owner, then extending it. If a reusable operation is buried in
   an adapter, move it to a neutral core and switch both callers to it. Create
   a new core only when no existing owner fits. Preserve upstream notices and
   fix dependencies in their source repositories.

## 2. Choose the owner

Give each package one primary role in [catalog.json](catalog.json). An export
is an API boundary. One package can provide several entries.

| Role | Owns | Example |
| --- | --- | --- |
| `core` | Reusable C99 data structures, algorithms and protocols with language-independent inputs and outputs | `bytes/ieee754.h`, `math/ziran_linalg.h`, `http/validation.h` |
| `service` | Explicit host operations and their portable client contracts | File pickers, audio devices, sockets |
| `compatibility` | Upstream names, defaults, shapes, state, exceptions and error timing | Requests, NumPy, raylib |
| `component` | Composition of existing capabilities into a reusable feature | Charts, icons, boards |

For example, [Requests](https://ziran.run/core?consumer=requests) owns
session defaults and response objects. It imports `http/client.c` for transport,
`text/utf8.c` for encoding and `bytes` for byte operations. A new client should
call those modules directly. [NumPy](https://ziran.run/core?consumer=numpy)
owns array shapes and dtype rules. Its dense operations use `math/ziran_linalg.h`,
its date conversion uses `time/gregorian.h` and its binary I/O shares
`bytes/ieee754.h` with `struct`.

Keep the graph acyclic. Core and service packages may depend only on other
cores and services. Isolate device I/O in providers behind one contract. Keep
language syntax in the frontend and upstream API choices in the adapter. Do not
put library names or special cases into the compiler or execution engine.

## 3. Register the module

- Follow [the repository workflow](repositories.md#source-development). Use a
  public `ziran/NAME` repository and record its full commit under `NAME` in [versions.json](versions.json).
  Update [the catalog](README.md) and [repository list](repositories.md).
- In `zx-package.json`, declare the library entries, dependencies, public
  headers, required assets and license. Keep host providers behind the same
  public entry. Export typed values through [zxv_export in zx_module_init](../docs/c99.md#typed-exports-and-generated-bindings).
  Run `npm run bindings -- modules/NAME` and `npm run bindings:check -- modules/NAME`.
- Check how TypeScript resolves the entry. For example, the `text` entry in
  `ziran/http` generates `text.d.ts`. Clients that import `./text.c` also need
  `text.c.d.ts`, which shares the generated declarations with one line,
  `export * from "./text.d";`. Keep existing `.ts` imports working by reexporting
  values and types from `./text.c`. ZX must be able to load the target of each
  reexport when it builds the application.
- For a core, add `"NAME": "source.c"` or its public C header to `core` in
  `catalog.json`. The source path is relative to the package. Other roles list
  package names. Keep each list sorted. Use a clear package description because
  the directory shows it to developers.
- Link an existing compatibility report in [site_core_links.py](../website/scripts/site_core_links.py).
  Follow the [coverage instructions](#when-to-change-coverage) for new APIs.

### Check dependency revisions before updating the SDK

Start with the changed core and work outward to its callers. For example, if
`bytes` changes, check both paths from `python` to `bytes`. Python imports it
directly and also uses it through `crypto`. Update and verify `crypto` first,
then set both dependencies in Python's `zx-package.json` to the verified commits.
Repeat for affected callers such as `python-urllib` and Requests.

For Python, run these commands from the SDK root. For another module, change
`module` and use the dependencies listed in its manifest.

```sh
module=python
cat "modules/$module/zx-package.json"
python3 -c 'import json; pins = json.load(open("modules/versions.json")); print(pins["bytes"], pins["crypto"])'
git -C modules/bytes rev-parse HEAD
git -C modules/crypto rev-parse HEAD
stage=$(mktemp -d /tmp/ziran-package.XXXXXXXX)
python3 tools/packages/zxpm.py build --root "modules/$module" --out "$stage"
python3 tools/packages/zxpm.py verify --staged "$stage" --ziran ./ziran
```

Each pinned dependency should agree across the manifest, the SDK index and
its checkout. A build checks direct peers, so repeat the check for each changed
package in the chain. [Staged verification](../tools/packages/README.md#building)
checks the artifacts. Rebuild from committed sources before publication if the
package, a peer or the toolchain had local edits.

## 4. Verify every language and publish the evidence

Use one C99 implementation from C99, TypeScript, JavaScript, Lua, Python and
Java. Each client must call the entry and assert an observable result. Thin
bindings may convert values. Keep algorithms and expected answers out of the
bindings. Exercise failures, boundary values and an existing consumer as well.

For [text and byte strings](../docs/c99.md#text-and-byte-strings), check the
same non-ASCII input in every frontend, including Lua. Include a character
outside the BMP such as `😀` to catch confusion between UTF-8 bytes, UTF-16
units and Unicode code points. For binary APIs, verify the exact bytes survive.

| Entry | Where to add examples |
| --- | --- |
| Python import, alias or builtin support entry | [python-libs](../examples/python-libs/README.md) using `cases.py` and the import inventory |
| Every other SDK library entry | [module-libraries](../examples/module-libraries/README.md) using the relevant `specs_*.py` |

Follow the selected guide to generate, run and report the matrix. For a focused
check, use the corresponding verifier with `--module http/text` or `--module requests`
and a fresh `--output` directory outside the checkout. Omit `--language` to run
all six. Keep failed, limited and unexercised cases visible. Refresh a complete
matrix from verified output. Never edit generated results to mark a pass.

When moving an entry to C99, type-check both the direct C import and any existing
TypeScript wrapper with the SDK's `tsconfig.json`. Run a real ZX client of each
path. For HTTP, the [generated client](../examples/module-libraries/entries/http_text/main.ts)
checks invalid requests through `text.c`. The [worked example](../examples/core/http/main.ts)
uses `text.ts` to fetch the public directory and should print `200`.

For a core, add runnable six-language examples under `examples/core/NAME/`
(`main.ts`, `main.js`, `main.c`, `main.lua`, `main.py` and `Main.java`). Write
its expected output and concise notes in [site_core_docs.py](../website/scripts/site_core_docs.py).
Describe the inputs, results and important failure cases for each public entry.
The directory reads signatures and type definitions from the SDK’s staged module
revisions. Stage the verified module pin before regenerating the directory.

Run these commands from the main repository after updating the examples. The
worked HTTP example uses the public Ziran site.

```sh
python3 tools/core_modules.py
npm run check:core
npm run site:core
npm run site:core -- --check-examples
python3 website/scripts/site_links.py
```

Check the API reference, callers and six example links on `/core/NAME`. For a new
benchmark follow the [measurement guide](../tests/benchmarks/core/README.md).
Verify the same `.zx` image on Linux and in Chromium for portable behavior.
Report which language, host and operation each check actually covered.

Push the verified module first, then commit its SDK pin, catalog, evidence,
regenerated directory and Unreleased note. Follow the [website workflow](../website/site/README.md#deployment)
when publishing. A push alone does not update the public directory.

## When to change [coverage](https://ziran.run/coverage)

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
   suite and its group in `website/scripts/site_reports.py`. Include the module and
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
> `modules/compatibility.md`. Research existing SDK and upstream C99 code first.
> Record sources, licenses and the reuse decision. Trace one call and reuse the owning primitives. Keep API-specific semantics in the adapter. Ship
> the registered entry, generated bindings and clients in all six languages. Verify the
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
> and measure its API on https://ziran.run/coverage.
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
