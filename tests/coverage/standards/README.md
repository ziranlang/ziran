# Data format standards

JSON and XML have their own versioned inventories, independent of language or
library exports. Refresh them with:

```sh
python3 tests/coverage/standards/refresh.py json
python3 tests/coverage/standards/refresh.py xml
```

Refresh verifies the exact public specification digest before extracting every
named grammar production. Unsupported productions remain in the denominator.
JSON measures the 30 RFC 8259 ABNF rules. XML measures the 85 numbered grammar
productions in XML 1.0 Fifth Edition, including its six compatibility productions.
The inventories describe grammar scope; they do not measure every prose
requirement, transport encoding, schema language, or an implementation's ABI.

Cases must identify their production and compare observed parsing or generation
with an independent reference. A frontend import or successful build alone does
not pass a production. Missing comparisons stay Untested. Reports identify each
frontend and runner actually exercised.

Run the behavior comparisons with:

```sh
npm run coverage:json -- --output /tmp/ziran-json.json
npm run coverage:xml -- --output /tmp/ziran-xml.json
```

JSON compares 54 accepted and rejected inputs with Node's JSON parser and
generator. C, Java, TypeScript, JavaScript, Lua and Python call the same portable
C99 parser API. Every case must agree on ZX, portable execution and native code.
Lua uses its production native provider and C/Wasm web bridge. The report freezes
the compiler, runtime, providers, headers, web artifacts and reference outputs.

XML compares 56 inputs with Chromium's DOMParser. The six frontends call the
native DOM host through a shared C99 binding. Observations include acceptance,
root name, namespace, text and the `a` and `b` attributes used by these fixtures.
The 36 exercised productions leave 49 productions Untested. Internal DTD cases
measure syntax; they do not establish DTD validation, external entity loading,
schemas or XML behavior on the other runners.
