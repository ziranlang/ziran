# Ziran website

Maintained sources for https://ziran-lang.org/. Deployed to the Cloudflare
Pages project `ziran` from this directory.

## Pages

The [showcase](https://ziran-lang.org/showcase) reads `apps.json` and WebP previews from
[the gallery repository](https://github.com/ziranlang/showcase) through `_worker.js`.
Use the Pages worker for local gallery previews. Merged pull requests from either host
reach the gallery after the five-minute mirror cycle and CDN cache interval.
The primary navigation lives in `scripts/header.html`. The docs, coverage and
UI gallery generators use `scripts/site_header.py` to mark the active section.
`python3 scripts/site_assets.py` also synchronizes hand-written pages. Load
`assets/header.js` before the stylesheets so the saved theme is applied before
first paint. The site theme and exported Material UI theme are independent.

- `index.html`, `get-started.html`, `examples.html`: hand-written
  pages. Every command, code sample and printed output on them was verified
  with this checkout's `./ziran`.
- `scripts/site_ui.py` builds `ui.html` from the live preview pages and their source examples.
- Mark code blocks with a language, for example `<pre><code class="language-c">`
  in HTML or `c` after the opening Markdown fence. Keep the source as plain text.
  The asset build bundles the Prism grammars in `scripts/site-syntax.js` into
  `assets/syntax.js` and loads them on pages with code samples.
- `/core` lists all shared C99 modules in [the catalog](../modules/catalog.json). Filter by a direct consumer with
  `/core?consumer=numpy` or inspect a report such as `/core/math`. Run
  `npm run site:core` to render dependencies, examples and the API reference from
  the module revisions staged in the main SDK. Run `npm run site:core -- --check-examples`
  to compare the [worked examples](../examples/core/) with their published output.
  The HTTP example fetches the live core directory. The other examples run offline.
  Keep package-level browsing on `/coverage`.
  Dated benchmarks come from `assets/core-results.json`. Follow the [measurement guide](../tests/benchmarks/core/README.md)
  before refreshing that file.
- `/coverage` compares the saved local measurements. Each report in
  `coverage/<suite>.html` serves its own `/coverage/<suite>` URL for `c`,
  `javascript`, `typescript`, `java`, `python`, `lua`, `love`, `libgdx`, `three`, `html`, `css`, `react`, `mui`, `x-charts`,
  `cui`, `xterm`, `marked`, `raylib`, `raygui`, `direct2d`, `json`, `xml`, `re`, `pathlib`,
  `collections`, `datetime`, `struct`, `random`, `requests`, `numpy`, `itertools`,
  `argparse` and `tkinter`. Each page embeds summary and measurement
  metadata in `#snapshot-data`. Commit the page with its versioned JSON shards in
  `site/assets/coverage/<suite>/`. Opening the explorer fetches the rows on demand. Each suite has
  its own measurement time, chart, searchable matrix and pinned evidence.
  A feature counts as exercised whether its cases pass or fail.
- Group one grid of standard ring cards into Languages, Frameworks, UI/graphics,
  Python libraries, Math/science/network, Web engines, Data format conformance,
  Document API compatibility and Platform APIs. HTML/CSS measure web engines;
  Marked retains its pinned API expectations separately from CommonMark/GFM
  specification fixtures. The explicit RFC 4180 CSV and IANA TSV
  profiles have separate selected inventories. Gnumeric XML, ODS and XLSX
  count selected file properties by direction on the Linux document service.
  Leave XLSX export untested until a real writer is measured. See the
  [format workflow](../tests/coverage/standards/README.md) for exact scope.
  The overview measures compatibility surfaces;
  the separate module inventory lists shared C99 implementations. Keep React,
  React Native and React DOM together. Show the pass rate and Passed, Failing and Untested counts. The
  TypeScript card counts syntax, declarations and conformance files. React Native and React DOM
  show absent exports as failing. Exposed names and declarations without behavioral evidence stay untested. Select either card for the names. Related checks belong
  in the individual reports. Keep overlapping samples out of inventory totals.
- Each language card shows the reference and date from its saved measurement. Refreshing
  an individual library leaves the language measurement unchanged. The language
  updater formats the selected detail page and rebuilds the overview from the
  saved language reports. Keep the detail page, result shards and index together.
  Run only complete suites for the public cards. For example, run
  `npm run coverage:typescript -- --output "$TMPDIR/typescript-report.json"`
  then `python3 scripts/site_coverage.py update --report "$TMPDIR/typescript-report.json"`.
  If the compiler changed after a TypeScript, JavaScript or Python run froze its
  tools, `update --archive` can publish an explicitly historical measurement.
  It checks the harness and publisher against the captured commit and requires
  unchanged test cases, SDK inputs, C99 headers and web sources. Rerun the
  suite to measure the new compiler.
- To measure [MUI X Charts](coverage/x-charts.html), run
  `node --experimental-transform-types tests/coverage/run.ts x-charts --output "$TMPDIR/chart-report.json"`
  and `python3 scripts/site_coverage.py update --report "$TMPDIR/chart-report.json"`.
  Multiple chart examples can exercise the same export.
- The Python card opens the [Python 3.13 compatibility report](coverage/python.html).
  Use the [Python coverage workflow](../tests/coverage/README.md#python) to update it.
- The Java language card opens the [Java SE 21 report](coverage/java.html). Use
  the [Java coverage workflow](../tests/coverage/README.md#java) to update it.
- The raylib and raygui cards link to separate inventories. Use the
  [C99 comparison workflow](../tests/coverage/README.md#raylib-and-raygui)
  to measure the two entries in `modules/raylib`.
- The libGDX card opens the [API report](coverage/libgdx.html). It links to the
  [Petal Catch instructions](../docs/libgdx.md#play-petal-catch). Use the
  [libGDX measurement workflow](../tests/coverage/README.md#libgdx) to update it.
- Framework cards open their live examples. Keep **Live example** and **Details**
  below the counts, and link counts to filtered reports. Language and web cards
  open their reports. Link language, framework, library and standards cards to the
  specification or public API manual. Grouped Python reports link each module
  category to its own manual. Keep exact test versions and input sources in
  measurement details and pinned evidence. Platform cards use inventory pins.
  `scripts/site_frameworks.py` registers these routes and builds `/examples/three`,
  `/examples/react`, `/examples/love`, `/examples/xterm` and `/examples/marked`
  from `examples/frameworks/`. Each C, TypeScript or Lua tab loads its own
  compiled program. All Material UI and CUI examples use the same tab behavior.
  The galleries compile one bundle per language and instantiate the selected
  view in a fresh frame.
- `/coverage/conformance` has a separate case explorer and JSON download.
  `/coverage/method` explains the measurements. The index forwards old
  fragments to the corresponding reports, including `#mui-evidence` to
  `/coverage/mui`. `#mui` and `#mui/Button` still open the component library.

  Rebuild the pages from their saved measurements after editing the shared
  `scripts/coverage.html` template, measurement guide or generators. These
  commands preserve the original inputs and times.

      python3 scripts/site_coverage.py render
      python3 scripts/site_conformance.py site/assets/conformance.json

  `/coverage/behavior` and the overview use `assets/behavior.json`. Merge new
  local results with `python3 scripts/site_behavior.py REPORT [...]`. See the
  [behavior runners](../tests/coverage/behavior/README.md) for platform requirements,
  source fingerprints, outcome rules and comparisons with previous runs.

  Update a suite's chart, cases, source hashes and searchable matrix together:

      python3 scripts/site_coverage.py capture css --output /tmp/ziran-css-inputs.json
      npm run coverage:css -- --output /tmp/ziran-css.json
      python3 scripts/site_coverage.py update --report /tmp/ziran-css.json --inputs /tmp/ziran-css-inputs.json
      node_modules/.bin/prettier --write site/coverage.html site/coverage/css.html

  For Three.js, install Chromium or point `CHROMIUM` at its executable. The
  browser runs the upstream graphics reference offline. Ziran runs one probe
  image through the ZX interpreter and native compiler. The report includes
  the validated source and artifact hashes used for that run.

      npm run coverage:three -- --output /tmp/ziran-three.json
      python3 scripts/site_coverage.py update --report /tmp/ziran-three.json
      node_modules/.bin/prettier --write site/coverage.html site/coverage/three.html

  Use `coverage:json` and `coverage:xml` for the pinned RFC 8259 and XML 1.0
  grammar inventories. Both exercise all six languages. XML measures the native
  DOM host; JSON measures ZX, portable execution and native code. See the
  [data format workflow](../tests/coverage/standards/README.md) for their scope.
  The [Python-compatible library workflow](../tests/coverage/pylibs/README.md)
  lists the library suites and their six-language C99 comparisons. Update each
  saved page from its actual suite report with `site_coverage.py update`.

  Use `marked` and `coverage:marked` to compare Markdown parsing, tokens,
  renderers and extensions across C, TypeScript and Lua against pinned Marked.
  Use `CC=clang-19` to compile the large native fixtures efficiently.
  Run `npm run bench:modules -- --output site/assets/module-performance.json`
  to time edits and bulk input for Marked and xterm on the ZX interpreter, as
  native executables and in the upstream libraries. Its `--prepare` and
  `--measure` options build here and time on the benchmark host. Render the
  coverage pages again to publish the timings alongside the API results.

  Use `xterm` and `coverage:xterm` for the terminal API and VT sequences. It
  compares all three languages with xterm.js in Node and headless Chromium.

  For JavaScript, run
  `npm run coverage:javascript -- --limit 54293 --seed 262 --output "$TMPDIR/javascript-report.json"`
  to select every eligible Test262 file and all registered library probes.
  The inventory includes every pinned Test262 file and global API entry. Helper
  modules, unsampled cases and unresolved references stay untested. A runtime
  pass requires agreement with the reference on the ZX interpreter, native
  executable and portable interpreter. The runner verifies the frozen tools,
  headers and runtime and checks live inputs through the end of the run.
  See [the coverage workflow](../tests/coverage/README.md#javascript--test262).
  For React and Material UI, use `react` and `mui` with `coverage:react` and
  `coverage:mui`. Both compare the pinned packages and ZX views in headless
  Chromium. Set `CHROMIUM` when the executable is outside PATH.
  For the public CUI binding, use `cui` and `coverage:cui` with Emscripten and
  headless Chromium. The report includes the Ziran host and CUI source hashes.
  Use `c` and `coverage:c` for the C99 language. Use `love` and `coverage:love` for the separate LÖVE API suite, which requires each case to pass on both native Lua/C and browser C/Wasm (requires native audio/graphics development packages, private Xvfb, Emscripten and Chromium). The updater rejects reports
  whose captured inputs changed during measurement, preserves the other suites,
  and records local modifications without linking them as committed source.
  Commit, push and deploy the refreshed report and index. Pushing compiler
  changes alone does not update this saved snapshot.

- `/mui` is the Material UI index. Each category and component has a separate
  page under `/mui/`. The overview runs `examples/material-gallery/showcase.tsx`.
  Its TSX and React components differ only in their two import paths. The TSX
  download includes a runnable entry and imports the accompanying stylesheet. Use
  `/mui/theme` to preview and export the shared theme. Each category page runs
  all of its examples and links them to their components.
  `scripts/site_mui.py` generates these pages from the templates and component
  notes under `scripts/mui/`. Each entry in `components.json` assigns a component
  to a working example in `examples/material-gallery/`. The same TSX supplies the
  preview and source panel. `site/assets/mui-preview.css` supplies the shared
  preview styles. The downloadable stylesheet includes the selected theme.
- `/cui` covers the public CUI functions in `tests/coverage/cui/inventory.json`.
  `scripts/site_cui.py` checks the inventory against `modules/cui/cui.c` and
  the example assignments in `scripts/cui/functions.json`. Each exported function
  in `examples/cui-gallery/examples.tsx` supplies both a live view and the source
  you can copy or download. `/cui/playground` combines them in a sampling console.
  The browser runs the module's own C renderer, built with Emscripten.
  Both libraries use `scripts/gallery.html`, `scripts/site_gallery.py` and
  the shared `assets/gallery.js` and `assets/gallery.css`. The generator in
  `scripts/gallery-examples.js` reads the example TSX syntax trees and emits
  Lua and C entries for the same modules. It requires the SDK TypeScript package
  and clang-format 19. Unsupported example syntax stops generation. Verify all
  three entry files whenever an example changes.
- `modules.html` serves the inventory at `/modules` with category and implementation
  filters. Each row's `module-category` cell supplies its category to the filter.
  `/modules#post-quantum` selects Cryptography. The inventory table switches to
  its `security-cell` columns for this category. Archived packages remain searchable
  and have an Archived state in the implementation filter.
  The reports and inventory share `assets/coverage.css` and use
  `assets/coverage.js` and `assets/coverage-modules.js` respectively.
- `benchmarks.html` opens with ZX01 and Uxn results for matched programs.
  The Runtimes menu shows only comparisons with verified outputs on both sides.
  `python3 scripts/site_benchmarks.py` rebuilds `assets/benchmark-pairs.json`
  from the [runtime capture](../tests/benchmarks/suites/omega-20261226/zx01.json)
  and the most recent successful Linux and web pair for each app. Run
  `python3 scripts/site_gui.py` first when changing the selected GUI capture. Use `--check`
  to verify pair counts, workloads, raw samples, medians, p95 and generated data.
  `node tests/benchmarks/test_comparisons.mjs` checks the rendered numbers,
  available controls, navigation and narrow layouts in an offline browser.
  Frameworks and games use saved reports from `assets/benchmark-platforms.json`.
  Selectors list only measured platforms. The Windows result for LÖVE is labeled
  Wine on Linux. Links retain the comparison, platform, measure and statistic.
  The workload runners document [LÖVE](../tests/benchmarks/love/README.md),
  [React Native](../tests/benchmarks/react-native/README.md),
  [cleverWASM](../tests/benchmarks/cleverwasm/README.md),
  [WASM-4](../tests/benchmarks/wasm4/README.md),
  [Material UI](../tests/benchmarks/mui/README.md) and
  [CUI](../tests/benchmarks/cui/README.md). Replace a report only with a complete
  experiment, retaining raw samples, source hashes and failures. The page computes
  median, mean, nearest-rank p95, range and population standard deviation from
  those samples. Summary ratios weight each verified workload equally; failures
  are excluded. Comparison bars state how much faster or slower ZX is than the
  selected reference; a dot plot shows the workload ratios. Expand a row for raw
  sample plots, median, mean, p95 and spread; exact numbers have their own dropdown.
  Full app reports require successful correctness validation. The Shovey view
  shows the current winner, median times, paired runs and per-metric charts.
  Keep performance goals, build history and diagnostic timings in the source
  report and performance plan. Keep Python and Tk on the Python page.
  [Shovey's full-game runner](../tests/benchmarks/applications/shovey/README.md)
  records startup, frame pacing, callback timings, peak RSS and package sizes.
  Run `python3 -B scripts/site_benchmarks.py --check`
  to validate the reports without writing the assets and
  `node tests/benchmarks/test_comparisons.mjs` to check the displayed medians.
  Only the seven rendered pairs determine the launch-to-exit result.
  Failed rows stay in the source report. They cannot appear as comparison options.
- `zx.html` embeds the illustrated guide, reader and technical reference from
  the pinned [zx-spec](../spec/zx-spec) repository. Change the guide, diagrams
  and print controls there. The SDK adds examples compiled from real programs.
  Follow the [reader build instructions](../spec/zx-spec/web/README.md), then
  run `python3 scripts/site_zx.py` and `python3 scripts/site_zx.py --check`.
  The build uses the pinned `modules/print` planner for A5 booklets on A4 sheets.
  Publish all three PDFs with the previews in `assets/zx-spec/`. The page
  records its source revision. `docs/zx.html` and `/docs/bundle` point to `/zx`.
- Benchmark charts display the current measured report for each platform.
  Historical optimization experiments stay in source reports; the public page
  has no experiment selector or progress cards.
- `docs.html` plus `docs/*.html`: rendered from the repository `docs/` by
  `python3 scripts/site_docs.py`. Links to other rendered guides stay on the
  site; links to repository files retain their complete Gitea source paths.

## Checks

- Run `python3 scripts/site_assets.py` before previewing or deploying. It builds
  the live framework pages and both galleries with `./ziran`, checks the examples against their pinned
  inventories and versions local CSS/JS URLs by content hash. Include the generated
  `site/mui.html`, `site/mui/`, `site/assets/mui-runtime/`, `site/cui.html`,
  `site/cui/`, `site/assets/cui-runtime/`, `site/examples/` and
  `site/assets/framework-runtime/` in the upload.
  These outputs are ignored by Git. The build requires all eight previews to
  start. It also checks the moving LÖVE scene and terminal prompt in all four
  language tabs before updating the chooser.
- The publishing runner keeps one compiled bundle per preview beside its gallery
  ccache. Only clean, pinned checkouts with matching SDK trees, examples,
  generators and tool versions can reuse those bytes. A miss rebuilds with
  `./ziran`. Page rendering, asset hashing, inventory checks and browser checks
  always run. Local builds continue to compile previews directly.
- `python3 scripts/site_links.py` verifies that every local href/src names a
  file in `site/` and every fragment names an id on its target page.
- `npm run format:check` covers changed JS/CSS.
- Browser verification: serve `site/` locally and capture phone and wide
  layouts in light and dark themes with a private headless Chromium.

Rebuild the documentation and check the complete site before pushing:

    python3 scripts/site_docs.py
    python3 scripts/site_assets.py
    node_modules/.bin/prettier --write site/*.html site/docs/*.html site/coverage/*.html
    python3 scripts/site_links.py

For a temporary local preview, run `python3 -m http.server --bind 127.0.0.1
--directory site 8000` and open `http://127.0.0.1:8000/coverage.html`.
Open `/coverage/typescript.html` or `/modules.html` directly in this static
preview. Use a Pages preview for extensionless navigation and redirects. Stop the preview
when verification is complete. Cloudflare's worker redirects `/cockpit` to
`/coverage` and both `/coverage-modules` and `/cockpit-modules` to `/modules`,
preserving query strings and browser fragments. Retired catalog entries under
`/modules/` still return HTTP 410.

## Deployment

A deploy replaces the whole site. The galleries and previews (`mui.html`, `mui/`,
`cui.html`, `cui/`, `examples/` and `assets/{mui,cui,framework}-runtime/`) are ignored build
outputs, so deploy only from a tree that has them; a deploy without them takes `/ui`,
`/mui` and `/cui` down. Deploy with the existing scoped Cloudflare credentials through:

    npm run site:deploy

It refuses when tracked site files are uncommitted, a generated output is missing, a
committed page names a runtime file that doesn't exist or `scripts/site_links.py` fails.
`python3 scripts/site_deploy.py --check` runs the checks without deploying.

Then verify the production asset matches the deployed file, for example
`https://ziran-lang.org/assets/logo-capybara.png`.
