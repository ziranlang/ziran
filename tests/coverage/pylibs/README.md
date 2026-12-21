# Python-compatible C99 library coverage

These suites inventory public module exports and the public members of the
classes exported by each pinned module and additional classes in `refresh.py`. Related modules have qualified
names in the same inventory. Underscore names are outside this public-name
scope. The inventories retain every selected name, including unsupported ones;
they do not claim to enumerate every submodule, overload or private API.

The reference is pinned to CPython 3.13.5, NumPy 2.2.4 and Requests 2.32.3.
`python3 tests/coverage/pylibs/refresh.py` rejects other versions and records
each inspected reference module's source hash. Builtin modules without a source
file record the hash of their sorted public names. These hashes identify the
inventory inputs; they are not archive checksums or binary compatibility scores.

Each case compares observable output with the reference Python implementation.
Each frontend performs the calls and observations. The Java driver translates
individual operations into Java and binds module exports and generic value
operations by name. JavaScript uses the TypeScript fixture with types stripped.
Only Python also runs as a compiled native executable in this suite.

All six frontends compile against the same snapshot of the SDK modules, C99
headers and Java bridge. The runner compares source hashes while preparing the
compiler and providers, then verifies the snapshot again after the comparisons.
The report records `frozen_imports_sha256` and the original input hashes. Later
checkout edits cannot change which module implementations a driver imports.

Requests uses a private loopback HTTP server. The cases check the actual request
method, URL, headers and body, along with redirects, response data and exceptions.
The inventory includes `urllib.parse`. Exercising every listed name does not
cover every transport option, proxy configuration or multipart upload.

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
