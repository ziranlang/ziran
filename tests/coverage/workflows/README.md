# React and Material UI workflows

Run the browser suites sequentially from the checkout root with the pinned npm dependencies, Node 22.18 or later, Chromium and Xvfb installed. The workflow report defaults to `/tmp/ziran-workflows.json`. A positional argument selects another path outside the checkout.

```sh
private_browser() {
  env -u DISPLAY -u WAYLAND_DISPLAY -u XAUTHORITY -u DBUS_SESSION_BUS_ADDRESS \
    HARMONY_DESKTOP_RECOVERY=0 ZIRAN_COVERAGE_XVFB=1 ZIRAN_COVERAGE_JOBS=1 \
    MAKEFLAGS=-j1 tools/private-display "$@"
}
python3 scripts/site_coverage.py capture react --output /tmp/ziran-react-inputs.json
private_browser npm run coverage:react -- --output /tmp/ziran-react.json
python3 scripts/site_coverage.py capture mui --output /tmp/ziran-mui-inputs.json
private_browser npm run coverage:mui -- --output /tmp/ziran-mui.json
private_browser node tests/coverage/workflows/run.ts
```

Each workflow runs in fresh Chromium pages at 1280×900 and 390×844, using the production React DOM and Material UI libraries and the checkout's web compiler. `apps.ts` maps imports and mounts the same TSX on each side. The poll already has a ZX entry, so only its reference gets a new root and an identity wrapper for `component`. The gallery and benchmark applications come from this checkout. `profile.tsx` is an in-memory editor with a dialog form and separate draft and saved states.

An upstream exception or mismatch with a required checkpoint leaves the comparison unresolved. A Ziran compilation failure, page exception, missing action target or differing checkpoint fails a case. The runner compiles all eight applications before launching Chromium. It checks the full source list and compiler hash across compilation, then verifies the private browser artifacts again after the journeys. Changes during either phase abort the measurement. The report includes both traces and SHA-256 hashes for the sources, compiler and artifacts. Later edits to source files cannot affect the prepared pages. No runner updates the site.

Accessibility observations follow the Chromium accessibility tree in child order. Names and rendered text are case-sensitive. Focus tests send keys to the current focus and read the active element or computed focused state. The measurements cover browser behavior only. They do not test speech output, native accessibility providers, real touch devices, persistence, or visual fidelity.
