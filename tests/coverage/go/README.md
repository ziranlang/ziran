# Go coverage

The [Go report](https://ziran.run/coverage/go) counts each grammar production
and each selected standard library function or method once. The grammar and
package runners keep independent source hashes and timestamps. Refreshing
either measurement updates the combined card and searchable inventory.
Third-party packages remain in the [package evidence](https://ziran.run/coverage/go-stdlib?depth=external#go-stdlib-features).

## Measuring the typed compiler separately

Run `python3 tests/coverage/go-stdlib/check.py --typed` from the SDK root to
compare the shared standard library examples through the typed compiler and
C99 frontend on ZX. The typed suite adds frontend programs covering

- JSON, binary and text encodings, regular expressions, URLs, images and gzip
- Ed25519, HMAC, HKDF, PEM, randomness, `crypto/subtle`, block and stream
  ciphers and authenticated encryption
- RSA key generation, PKCS #1 encoding, signatures and encryption
- X.509 object identifiers, Ed25519 certificate requests, local chain and
  hostname verification, certificate pools, signed revocation lists, EC keys
  and legacy PEM round trips
- Concurrency, maps, flags, time, structured logging, logger panics and fatal
  exits, arbitrary-precision numbers, pinning, panic recovery and type errors
- Buffered I/O, file transfers, pipe deadlines and raw descriptor callbacks,
  descriptor metadata, directory records, rooted filesystem operations,
  direct and directory-relative file operations, links and file timestamps,
  syscall argument vectors, timestamps, error codes and signal descriptions,
  `//go:embed` strings, byte slices and filesystems, SQL nullable values and
  conversions, subprocess pipes, process control, signals and memory mapping
- Network interfaces, numeric IP and port resolution, network errors, Unix
  streams and datagrams, socket conversion to and from `os.File`, sender
  addresses, file descriptor passing, truncated control messages, HTTP messages,
  cookies, forms, multipart uploads, routing, origin checks, file serving and
  range requests

The certificate test sets `SSL_CERT_FILE` and `SSL_CERT_DIR` only in its own
process. It checks a failed bundle read and verifies a chain using a temporary
local CA. `SetFallbackRoots` is tested only for rejection of nil input. The RSA
example exercises `GenerateMultiPrimeKey` by checking an invalid prime count.

The address checks use numeric inputs. DNS and Internet transports remain untested.
The HTTP examples run locally without opening a listener or contacting a remote
server. The process example checks `WithHandle` rejection after `Wait`. The ZX
process provider uses PIDs. The `crypto/subtle` checks compare results only.
ZX has no hardware data-independent timing mode.

Append example names such as `files json_stream` for a focused check. Use
`native_files` and `native_process` for the frontend's own `files.go` and
`process.go`. The frontend programs use Go's builtin `println` as well as
`fmt`, so their comparison includes both stdout and stderr. Filesystem tests
that create relative paths run in separate temporary directories. The totals
count distinct calls in the pinned standard library inventory. A failing
example takes precedence when several programs exercise the same API.
Without `--typed` it checks the default SDK frontend and the C99 modules its
adapters link.

The default SDK and typed compiler also have separate test programs. To list the
API calls made by one or more independent typed examples, pass their paths
after `--` from the SDK root.

```sh
cases=src/compiler/frontends/go/native/tests
go run tests/coverage/go-stdlib/calls.go -- "$cases/json_api.go" "$cases/ed25519_verify.go"
```

The JSON API example calls all 48 selected `encoding/json` functions and methods.
It checks streams, number text, formatting, option values and errors. Two
obsolete error types are constructed directly because Go no longer returns them.
The record test checks escaped strings, invalid UTF-8, truncation, integer bounds
and input buffer reuse. The Ed25519 example calls all 11 selected functions and methods. It checks
key generation and export, signatures with contexts and prehashes, and errors.
Run the [typed comparisons](../../../src/compiler/frontends/go/native/README.md)
to check execution against Go. Direct calls alone do not earn coverage. These
checks leave the default SDK report unchanged.

## Grammar coverage

Run `python3 tests/coverage/go/refresh.py` with Go 1.27.4 on PATH to rebuild
all named EBNF productions from the toolchain's pinned `doc/go_spec.html`.
Run `node tests/coverage/run.ts go --output "$TMPDIR/go-results.json"`
from the SDK root. Add `--require-complete` to reject untested rules.

The reference compiler runs each Go program independently. Ziran compiles
the same source, then the ZX interpreter, portable JavaScript interpreter
and native executable must all match reference stdout. A production can
share an example with other productions. Every assigned example must pass.
This measures examples of grammar productions. It does not measure every
alternative, diagnostic, numeric edge case or standard library API.

## Scope

The frontend accepts one or more explicit `package main` files. See the
[multi-file example](../../../docs/cli.md#build-a-go-main-package). Run the examples
under `src/compiler/frontends/go/tests/` with `./ziran run path/to/file.go`.
Only the reference checks and inventory refresh require the Go toolchain.

The suite checks 166 productions with 184 rule examples across 12 programs. It tests selected
uses of `fmt.Println`, integer constraints, pointers, closures, method
expressions, type switches and backward jumps. The channel example exercises
a queued sender, buffered integer messages and a receive with a default case.
It does not establish general scheduling, blocking or unbuffered rendezvous.

Additional examples compare integer and floating division, multiple return
values, parallel assignment, slice sharing, capacity limits, overlapping
copies, zero values, map updates and comma-ok lookups. Collection tests use
scalar elements. Numbers use ZX numeric values. Large integers, arbitrary
byte strings, array value copies, general interfaces and complete static type
checking remain outside the verified behavior.

The compiler supports selected standard library functions. See the separate
[function inventory](../go-stdlib/inventory.json) and examples below.

Run `python3 src/compiler/frontends/go/tests/check.py` for additional comparisons
against Go, including multi-file packages in both input orders, alias scopes,
initialization order, duplicate source files and invalid package declarations.
These checks are separate from the grammar score.

## Library coverage

Run these commands at the SDK root with Go 1.27.4 on Linux amd64.

```sh
go run tests/coverage/go-stdlib/refresh.go
python3 tests/coverage/go-stdlib/check.py
node tests/coverage/run.ts go-stdlib --output "$TMPDIR/go-stdlib.json"
python3 website/scripts/site_reports.py update --report "$TMPDIR/go-stdlib.json"
```

The generator counts direct imports in `go list std cmd` with cgo enabled.
It ranks public standard packages by importing package count, breaking ties
by import path. It excludes `unsafe`, commands, internal and vendored targets.
The first 16 packages plus `context`, `encoding/json`, `path` and `cmp` come
first. `refresh.go` then lists every other library the Waozi server imports,
including four third-party packages at the versions that server pins. Together
59 packages supply 2,627 exported functions and exported methods of exported
types. The denominator includes untested entries. The compiler does not import
third-party packages yet, so all of theirs are untested. Interface methods,
constants and types are outside it. Update the two lists in `refresh.go` when
the server gains a library.
Each source digest covers the selected Go files in filename order, including
filenames and byte lengths.

The quick check and Go frontend suite both run
`src/compiler/frontends/go/tests/sdk/go_modules.py`. It inspects compiled
images to verify that each required C99 module is linked exactly once.
The `encoding/hex` adapter uses the shared `ziran/bytes` codec. Go owns the
slice updates, partially decoded result and first invalid byte error.

The [examples](../go-stdlib/programs) run directly with Go. The quick check
builds and runs saved ZX images. The full suite also compares portable and
native stdout. Stream examples use the same input fixtures on each runner.
Exit and fatal logging examples also compare the child process exit status. `calls.go` type-checks the programs, collects their direct calls and omits the `fmt.Println`
output harness outside the formatting examples. Every associated program
must pass for a function or method to earn credit. A method call through an
interface earns none. The 742 checks exercise 650 distinct standard library entries.
The logging example checks caller depth, file names, line numbers and prefix
placement for both package functions and individual loggers.
Binary and hexadecimal float checks include signed zero, exponent carry,
ties to even, complex values and round trips through the subnormal range.
Complex parsing checks cover signed components, NaN, overflow and syntax errors.

Before the expansion, the Go frontend at `1742fa1` accepted four example
programs exercising 30 functions. Two of those functions also appeared in
failing examples. The local baseline was 28 of 542 passing all examples.
The final programs additionally probe `fmt.Errorf` in the error example,
which already failed at the import of `errors` in the baseline.

These examples sample behavior. In particular the path checks use Unix
separators, the text checks use valid UTF-8, and the formatting tests use
scalar values and basic verbs. JSON cases cover scalar values, maps, slices,
mixed token and value reads, byte offsets, exact number text, indented output
and boolean option queries. Struct examples cover embedded fields, name conflicts,
`omitempty`, `string`, duplicate keys and strict decoding. The wider JSON v2 API
remains untested. The examples do not establish arbitrary byte-string
round trips, all Unicode case mappings, all format flags or complete packages.

The Linux filesystem cases create private temporary trees. The portable
worker builds a Node-API provider for pipe2, openat2, posix_spawn and waitpid
from the same C headers as the native host. This requires Node development
headers and Linux openat2 support. The child tests use the default file list,
explicit working directories and status checks. They do not cover descriptor
remapping. CopyFS is exercised with DirFS as the source.

Runtime checks use statement PCs and per-goroutine frames on the cooperative
scheduler. They cover forced collections, live heap bytes, nested thread
bindings, the configured GOROOT and the ZX frontend's Go language version.
They do not measure parallel execution, cgo interoperability or the full
MemStats structure. The portable Node worker uses `--expose-gc`.

Profiling samples CPU activity at Go statement boundaries and tracks slice
backing arrays for memory profiles. Traces contain clock, scheduler and heap
measurements in Go trace v2 format. The cleanup example exercises registration,
cancellation, invalid arguments and live objects, without assuming a deadline
for asynchronous callbacks. The Linux breakpoint test uses a parent debugger
for each executable and checks that one SIGTRAP occurs before normal exit.
