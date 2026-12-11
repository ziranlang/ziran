# LÖVE API coverage

This suite measures the production LÖVE C implementation through compiled Lua,
separately from Lua language coverage. The complete pinned 11.5 API inventory
includes functions, callbacks, declared object methods and enum values across
all modules. Unsupported APIs remain untested; variants and inherited methods
are not counted again. Passing a case does not establish full API compatibility.

Run `npm run coverage:love -- --output /tmp/ziran-love.json`. This requires the
Linux native build dependencies in `modules/love/native.json`, its audio service
packages, and `xvfb-run`. All window operations use a private display. The Lua
fixture is imported by a TS entry so it can finish without the default game loop.
Build/runtime failures abort measurement; assertion failures remain in the report.

Refresh the reference with `python3 tests/coverage/love/refresh.py --lua /path/to/lua`.
The script pins the upstream API commit and records the archive SHA-256.

Publish measured evidence with `scripts/site_coverage.py capture love`, run the
suite, then `scripts/site_coverage.py update` (see `site/README.md`). Capture and
measure with the same environment and current source tree.
