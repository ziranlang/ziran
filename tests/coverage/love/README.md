# LÖVE API coverage

This suite measures the production LÖVE C implementation through compiled Lua,
separately from Lua language coverage. The complete pinned 11.5 API inventory
includes functions, callbacks, declared object methods and enum values across
all modules. Unsupported APIs remain untested; variants and inherited methods
are not counted again. Passing a case does not establish full API compatibility.

Run `npm run coverage:love -- --output /tmp/ziran-love.json`. This requires the
Linux native build dependencies in `modules/love/native.json`, its audio service
packages, `xvfb-run`, Emscripten and Chromium (`CHROMIUM` overrides its executable).
Native window operations use a private display; the browser uses a private
headless profile and WebGL2 software rendering. The Lua
fixture is imported by a TS entry so it can finish without the default game loop.
Build/runtime failures abort measurement; assertion failures remain in the report.
Every registered case runs on native Lua/C and browser C/Wasm, and passes only
when both backends pass. Explicit driver settings assert each host's OS and
screen-keyboard behavior. Browser results come from the generated page and
its production providers, not the JavaScript ZX interpreter.
The shared runner also includes this suite in `all` and `publish`, or selects it
with `node tests/coverage/run.ts love`.

Cases check pixel buffers, clipped and overlapping copies, callback results and
errors, global and independent random generator state, all Transform and
BézierCurve methods (including matrix layouts, composition, inverse round trips,
control-point wrapping, derivative values and subdivided polygons), graphics
transforms and state, canvas targets,
quad geometry, input queries, event queues and timer/window queries. Drawing
pixels, every argument variant and other hosts are not established by these
cases. Smooth and rough line styles affect stroke geometry; the API cases
check their state round trips, not complete raster conformance.

Refresh the reference with `python3 tests/coverage/love/refresh.py --lua /path/to/lua`.
The script pins the upstream API commit and records the archive SHA-256.

Publish measured evidence with `scripts/site_coverage.py capture love`, run the
suite, then `scripts/site_coverage.py update` (see `site/README.md`). Capture and
measure with the same environment and current source tree.
