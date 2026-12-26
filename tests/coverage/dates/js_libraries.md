# JavaScript date library comparisons

Run from the SDK root with the npm prefix prepared in [README.md](README.md).

```sh
python3 tests/coverage/dates/js_libraries.py "$refs"
```

Use `--calendar-only` for the focused date-fns calendar checks. The full run
executes `date_fns_calendar.js`, `js_libraries.js` and every `*_extra.js` probe.
Use `--probe date_fns_extra.js` to rerun an individual program.

The runner links the local SDK entries in a temporary project. It runs the
same source in Node, Ziran JavaScript and Ziran TypeScript under UTC and
America/New_York. It compares each output line, including the member name,
before counting a check. Pass `--write` to regenerate the inventory after
an intentional change. Each matched input counts once per zone across both
frontends. The inventory records root export names for date-fns, the Day.js
factory and its own static and prototype names, and Luxon exports and their
own static and prototype names. It skips function metadata, constructors,
symbols and names beginning with `$`, `#` or `_`. Reflection can include
undocumented helpers. It does not enumerate plugins, subpaths or overloads.

`members` is the pinned upstream surface. `checks` contains only members
with matching behavior in the probes. `programs` records the source files that exercised each checked member. Other members are untested. A match
covers the tested inputs only. Run the six-frontend examples separately
with `examples/module-libraries/verify.py` and `--module javascript/date-fns`,
`--module javascript/dayjs` and `--module javascript/luxon`.
