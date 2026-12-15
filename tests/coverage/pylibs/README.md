# Python-compatible C99 library coverage

These suites inventory public module exports and the public members of the
classes explicitly listed in `refresh.py`. Related modules have qualified
names in the same inventory. Underscore names are outside this public-name
scope. The inventories retain every selected name, including unsupported ones;
they do not claim to enumerate every submodule, overload or private API.

The reference is pinned to CPython 3.13.5, NumPy 2.2.4 and Requests 2.32.3.
`python3 tests/coverage/pylibs/refresh.py` rejects other versions and records
each inspected reference module's source hash. Builtin modules without a source
file record the hash of their sorted public names. These hashes identify the
inventory inputs; they are not archive checksums or binary compatibility scores.

Each case compares observable output with the reference Python implementation.
Most Python, TypeScript, JavaScript, Lua and C probes use shared C99 modules. Java calls
the C99 comparison program through a named `Probe.run()` binding, so its result
measures that language's access to the shared implementation, not Java's standard
library. JavaScript fixtures are the TypeScript fixture with types stripped.
The report lists the execution paths actually tested. Only Python also measures
a compiled native executable in this suite.

The [Tkinter program](../tkinter/behavior.py) runs on CPython, the ZX interpreter
and a native Linux executable. Each uses a fresh home directory and private Xvfb
display. The Python adapter calls the system Tcl/Tk libraries, including real
modal dialogs. The runner compares named observations and the callback error
output. It exercises inherited methods on each selected class. Separate
cross-language probes cover the portable C99 bindings. Only the Python runners
receive credit for the full Tkinter program.

For example:

```sh
npm run coverage:datetime -- --output /tmp/ziran-datetime.json
npm run coverage:itertools -- --output /tmp/ziran-itertools.json
npm run coverage:argparse -- --output /tmp/ziran-argparse.json
npm run coverage:tkinter -- --output /tmp/ziran-tkinter.json
```

A passing name means only its listed cases matched the reference. Remaining
names stay Untested. Exceptions, missing observations and unsupported calls
fail their measured path; they receive no passing credit.
