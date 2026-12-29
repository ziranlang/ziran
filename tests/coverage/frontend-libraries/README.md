# Frontend library comparisons

From the SDK root, select one suite per command or omit the name for all three.

```sh
node tests/coverage/frontend-libraries/check.ts go
node tests/coverage/frontend-libraries/check.ts kotlin
node tests/coverage/frontend-libraries/check.ts pascalscript
```

Each row measures one named API on the ZX interpreter. The check builds a fresh
image, requires successful execution and compares exact stdout including blank
lines. A build error, timeout or mismatch fails the row. Missing reference tools
abort the check. No rows are skipped or presumed unsupported. APIs outside the
fixtures remain unmeasured. Helpers and repeated calls earn no additional rows.

- Go 1.27.4 runs each single-file program independently. The existing Go library
  inventory tracks package functions. Here the targets are receiver methods on
  `strings.Reader` and `bytes.Buffer`, including short reads, seek state, UTF-8
  byte counts and shared buffer storage. These examples use valid UTF-8.
- Kotlin uses the [existing Kotlin 2.2.0 JVM oracle](../kotlin/README.md) with
  a separate batch of `kotlin.text` examples. These use ASCII strings, default
  arguments and literal delimiters. They do not cover every overload.
- Pascal Script uses hand-calculated values for built-in string routines and
  integer conversions. `Copy`, `Pos`, `Delete` and `Insert` use one-based
  positions. Both `.ps` and `.script` must match the same result. This samples
  frontend built-ins without assuming any external host registrations.

To integrate, inventory receiver methods and library routines separately from Go
package functions, grammar rules and Pascal tokens. Register distinct suites and
retain the executor scope when publishing observations. No native executable or
portable JavaScript result can be inferred from this check.
