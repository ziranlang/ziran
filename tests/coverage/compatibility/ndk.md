# Android NDK behavior

Run `npm run coverage:android-ndk -- --report "$TMPDIR/ndk.json"` on Linux x86-64.
Both x86 ABIs execute natively. Run on a host with IA32 support and unprivileged
user and PID namespaces. A private PID namespace keeps 32-bit Bionic process IDs
below 65,536 without changing host settings. No emulator is used.

After coordinating access to the shared Moto, add `--moto` for the ARMv7
reference. The runner waits up to five minutes for the shared phone lock,
verifies the serial, ABI and uploaded executable hash, runs the probe in
`/data/local/tmp` and verifies removal before releasing the lock.
The Moto runs Android API 28. The statically linked NDK code targets API 35.
The test exercises that static code and makes no claim about Android 35 OS
services. `--inventory-only` checks the pinned symbols without compiling or awarding credit.
The denominator includes all 18,453 versioned entries across four ABIs.

Run `python3 -B tests/coverage/compatibility/ndk_arm64_reference.py` to
cross-link the static reference programs for AArch64. Pass program names
such as `base zlib cxxabi threadexit` to select a subset. This checks each
export against its library in the pinned inventory, verifies the NDK archive
hashes and checks the resulting ELF architecture. The 115 programs linked
1,743 distinct exports, including self-process vector transfers, thread lifecycle, heap, child process,
session, credential and namespace calls. The link check executes no ARM64 programs and writes
no benchmark or coverage report.

For a reserved physical ARM64 device, the separate driver
`python3 -B tests/benchmarks/coverage/android_arm64.py base --record DIR
--physical-serial SERIAL` requires the reservation's `ANDROID_SERIAL` and
checks the physical serial, primary ABI, kernel architecture and executable
hash before launch. It leaves ARMv7 measurements independent. Select each
program explicitly. One warmup and nine measured launches must agree, and
the times include ADB transport. Use `base --verify DIR` with the same driver
to rebuild the reference and validate the receipt offline. Existing receipts
are never overwritten. A receipt alone provides no guest or coverage result.

Use `python3 -B tests/benchmarks/coverage/android_arm64_pair.py base DIR/base.json`
to check the rebuilt physical reference against a fresh host run. The guest
source and observer hashes must match the receipt. Both x86 controls must pass
and supply identical ZX and native outputs across the full inventory. Add
`--output NEW_DIR` during a quiet timing window to save a disjoint ARM64
report and benchmark. The runner leaves existing reports untouched. Each
ARM64 program must still pass report validation before publication.

The Pixel 4a (API 33) ran the static API 35 base, extensions, POSIX and I/O
programs. The four receipts in `tests/benchmarks/coverage/android-ndk-arm64/`
cover 839 distinct ARM64 exports and 2,503 cases after both executor comparisons.
The separate phone timings include wireless ADB. The report rechecks the device,
program identity, raw output and all nine phone samples for each capture.

Run `python3 -B tests/coverage/compatibility/ndk_auxv_reference.py` for eleven
`getauxval` checks on each x86 ABI and an ARMv7 link check. They cover real
and effective user and group IDs, page size, clock ticks, the executable
path, secure execution, missing keys and `errno` preservation. Select `auxv` in the ARM64 link check above for the
same program. These reference results carry no execution credit for ZX.

Run `python3 -B tests/coverage/compatibility/ndk_nnapi_reference.py` to
cross-link 44 API 28 neural network checks on all four ABIs. The program
checks model and execution state, broadcast multiplication and addition,
four fused activations and shared memory. It closes the original descriptor
before binding constants and ports, checks the file and slice offsets and
verifies bytes outside each output. The linker check requires calls and
imports for 19 targets, five cleanup functions and the shared memory helper.
Linking alone awards no coverage.

Run `python3 -B tests/coverage/compatibility/ndk_hardwarebuffer_reference.py`
to cross-link 38 API 28 CPU buffer checks for all four ABIs. The program
uses the reported row stride to check full and partial writes to RGBA8888,
RGB565 and byte buffers. It checks the unlock fence, reference lifetime,
invalid allocation requests and invalid lock flags. Unix stream, datagram and
sequenced packet cases release the sender before receipt or read back a
receiver's writes after releasing the received handle. The reference requires
versioned `libnativewindow.so` calls. The same names in `libandroid.so`
receive no credit. Release is a cleanup call.

Run `python3 tests/coverage/compatibility/ndk_imagereader_reference.py` with
`PYTHONPATH=tests/coverage:tests/coverage/compatibility` to cross-link the API
28 image queue checks for all four ABIs. The program posts RGBA8888 frames
through the reader's window. On the Android 9 Moto, posting a second CPU
frame replaces the pending one before either acquisition method gets it.
The 81 checks distinguish this from discarding an already acquired frame.
They cover synchronous and asynchronous next and latest acquisition, the
two-image limit, slot reuse, plane layout, hardware buffer shape and reader
closure. Before reading async pixels, the caller waits on and closes any
returned fence. The guest finishes CPU writes before posting and returns
`-1` for an immediately readable frame.
The reference checks calls and imports for 28 exports from `libmediandk.so`
and `libnativewindow.so`. The guest supports CPU RGBA8888 frames only.

All three commands check link stubs and imports. Add `--moto` to run the
ARMv7 program once on the reserved Moto. Each function address must resolve
to the expected system library. The driver checks the pinned library hashes
before and after each run, including `libandroid.so` for neural network
shared memory and `libnativewindow.so` for the image reader.

For paired measurements use `python3 tests/benchmarks/coverage/android_system.py
imagereader --record-moto PATH`, then `imagereader --use-moto PATH` with the
same driver. Select `nnapi` or `hardwarebuffer` for the other two programs.
The Moto and both host executors agreed on all 163 checks. Only the additional
`--report FILE` option on the host records paired timings and coverage.

The published 119 programs cover 28,810 cases and verify 5,252 entries. The
i686 reference accounts for 1,711 entries, x86-64 for 1,667 and ARMv7 for
1,874. The other 13,201 entries remain unverified. The benchmark stores nine measured samples
per executor after one warmup. The separate ARMv7 timings include USB ADB.

The Moto passed the timer, finalizer, environment, account and numeric address
programs. It disagreed on invalid flags for `splice`, `tee` and `vmsplice`,
`listen` on a datagram socket, and four `memfd_create` checks covering future
writes and executable modes. The affected exports remain unverified on ARMv7.
The separate socket, file lock, watch queue and signal delivery programs
passed on ARMv7. The timed runs also cover terminal requests, interface list
release, log masks, assertion failures, the system C++ ABI and the ARM EABI
memory helpers. The report counts each program only on measured ABIs.

The static references use r28c Clang targeting API 35 with builtins disabled.
Resource configuration, media format and engine discovery use the Moto's
API 28 system libraries and verify the addresses of the resolved exports. The harness
checks each unresolved call in the original object and its definition after linking
against the pinned static NDK archives. Bionic provides `ldexp` in libc and the
remaining tested math functions in libm. Bionic supplies startup and stdout. The SDK's
shared objects are link stubs and never supply reference behavior.

The libc checks cover ASCII classification, case conversion, integer arithmetic,
byte and wide strings, and memory operations. Predicates are compared as truth
values and comparisons by sign. String writes check the returned pointer and
all 12 destination elements, including padding and the untouched tail. `text`
and `wide` start each case with `abrba` followed by seven zero elements. The
reference calls exported ctype functions directly to bypass header inlining.

Number parsing checks both the value and the first unconsumed character.
UTF-8 cases check converted bytes, wide values, lengths and incomplete state.
Additional probes check overlapping moves, tokenization, sorting, searches,
heap writes, zero initialization and preservation across reallocation.

The stream tests use anonymous temporary files for buffered I/O.
They check byte and wide character round trips, EOF, pushback, file positions,
buffer modes and partial binary reads. Formatting and scanning compare the
reported counts as well as the written text or assigned values. Variadic
probes pass an actual `va_list`. UTC tests cover a pre-epoch second, the
Unix epoch and leap day in 2000. Local calendar conversions run with the
fixed POSIX `TZ=UTC0` setting and normalize February 30 to March 1. Bionic
on Linux can warn that Android's zone database is absent. The separate timezone tests below
check named zones and daylight saving transitions without awarding credit for them.

Named file checks reopen in append mode, rename the file and remove it while
reading from an open handle. Bionic uses an isolated working directory and
ZX uses its in-image file namespace. The capture validates stdout bytes and
return values, redirects stdin for narrow and wide scans, clears EOF after a
short read and checks stderr by reading back a redirected diagnostic. The
`tmpnam` test checks distinct nonempty names without opening either name.
It also checks a controlled environment variable, delivery and suppression of
SIGINT, time output arguments and nondecreasing CPU time. These checks do
not measure asynchronous signal delivery or clock accuracy.

The four double classification functions bypass Bionic's macros and check
negative zero, positive and negative finite values, both infinities and NaN.
The heap probe frees a block and a null pointer, then writes a surviving
allocation. Seed checks require sixteen in-range draws, a different sequence
with a different seed and exact replay after reseeding. They do not require
the two libraries to use the same random number generator. Nonlocal jumps
must preserve volatile state, map a zero argument to one and return 17 on
the second jump to the same environment.

The floating-point environment probes check rounding mode selection and
restoration plus explicit exception flags, including clearing a subset and
merging saved and pending flags. Each case saves and restores the environment.
Arithmetic under nondefault rounding modes and automatic exception raising
remain untested. `nextafter`, `nexttoward` and their float variants must return
the exact adjacent value in both directions.

One C99 program writes each binary64 result as two words and runs through
the ZX interpreter and native compiler. For complex
results it checks real and imaginary parts separately. For `modf`, `remquo`
and `frexp` it checks both the return value and output argument. Both must agree
with the reference on signs, including zero, and within relative tolerance 2e-6
for float or 2e-13 otherwise. Long double is compared after conversion to double.
The check covers these finite values only. It cannot establish dynamic binding,
full long double precision or compatibility with unmeasured ABIs.

`python3 tests/benchmarks/coverage/android_ndk.py` saves nine launch-to-exit
samples per executor under `tests/benchmarks/coverage`. The launch order rotates
and every result must reproduce the validated warmup. This measures the entire
program including output, with compilation excluded. Pass
`--moto --report website/site/assets/android-ndk-coverage.json` for the three-ABI
measurement and the matching behavior evidence from the timed build. The host
rotates the two references and both ZX executors inside the namespace. The
separate ARMv7 samples include USB ADB transport. Compare those timings only
with other measurements using the same transport.

## Extension measurements

Run `npm run coverage:android-ndk -- --extensions` for a fresh comparison.
Use `python3 tests/benchmarks/coverage/android_ndk.py --extensions --report website/site/assets/android-ndk-extensions.json`
for the nine-round benchmark and evidence. Add `--moto` to both commands
only after coordinating device access. The original and extension builds
have separate input hashes, artifact hashes and timing samples. Each build
uses the same complete API 35 inventory. The extension download omits
unmeasured rows already listed in the original download. The site checks
both captures against the pin and rejects a missing, repeated, overlapping
or unknown measurement before calculating totals.

The extension program enables `_GNU_SOURCE` on both sides. Each output bit
represents a checked postcondition. The reference must satisfy every one.
The probes bypass header-only aliases for bit scans, locale conversions and
network byte order. They check external relocations and the static definitions
in the linked ELF. Tests include unterminated input at a bound, untouched
buffer tails, independent duplicate strings, empty tokens, C locale handles,
number endpoints and both signatures of `strerror_r`. The C locale checks
cover ASCII classification, not general Unicode case folding. The error text
checks use Bionic's wording in the extended C headers.

The UTF-16 and UTF-32 cases exercise partial input, surrogate pairs, invalid
sequences and the bytes Bionic accepts in its encoder. Bounded conversions
also check the resulting source position. Signal sets cover every bit of
each target's set and reject invalid numbers without changing members.
These tests do not change the host signal mask. Tree, hash and path cases
check caller-owned keys, visitation order and both basename variants.
IPv4, IPv6, Ethernet and NSAP tests use numeric addresses without sockets.

Stream cases check partial elements, delimiter retention, embedded NUL,
EOF and error flags, caller buffers, appending and seeking on small files.
They do not exercise concurrent access or files larger than the portable
image can address. Calendar tests use `TZ=UTC0`. An intentional `reallocarray`
overflow can print a Bionic diagnostic. Its return value, `errno` and the
original allocation are checked. Reentrant random numbers must replay for
matching seeds within each implementation. Floating-point checks include
both outputs of `sincos`, gamma signs and the nearest representable value
on either side of one relative to each target's `LDBL_EPSILON`.

## POSIX attributes and checked libc calls

Run `npm run coverage:android-ndk -- --posix` for the additional comparison.
Its program exercises caller-owned thread, barrier, condition, mutex,
read-write lock and spawn attributes. It sets and retrieves priorities,
policies, signal masks and default handlers without starting processes or
threads. Stack and signal checks use the target's own minimum and set width.
The Bionic condition flags stay enabled when a second call writes zero.
Reinitialization clears them. The CPU set tests use dynamically sized masks,
including one larger than the fixed set. The resolver cases read and write
unaligned fields and inspect local error and IPv6 address objects offline.

The probe also calls the external floating-point classification routines and
checked memory, string, formatting and stream symbols. It verifies the returned
pointers, byte counts, truncation, padding and untouched bytes. In Bionic the
second bound on `__stpncpy_chk2` changes the return convention compared with
`__stpncpy_chk`. The two-bound routine returns the destination.

Run `python3 -B tests/coverage/compatibility/ndk_assertions.py` to compare
`__assert` and `__assert2` on the two x86 Bionic references, ZX and native.
The default run checks the ARMv7 link. With the shared Moto available, use
`python3 -B tests/coverage/compatibility/ndk_assertions.py --moto` to run only
the physical reference. A parent on the device reads the exact diagnostic and
uses `waitpid` to distinguish a signal from a shell exit code. Each of the
eight calls must emit the exact
application diagnostic and die by `SIGABRT` without running normal cleanup.
An ordinary exit with code 134 and a direct `abort()` distinguish those
paths. The checks also exercise disabled macro evaluation under `NDEBUG`.
Linux Bionic emits a second tagged line on stderr. The image emits the
application line only. The timed `--assertions` program measures all ten
children in each round. The ordinary exit control must pass and earns no
API credit. These checks do not verify Android logcat.

Run `python3 tests/coverage/compatibility/ndk_checked_failures.py` after building
the compiler and runner. Each intentionally short bound runs in a separate
process and must terminate with `SIGABRT`, like the `abort()` control. Python
runs as PID 1 inside the private namespace and reads the actual status of each
child. This avoids treating an ordinary exit with code 127 as a signal.
A normal return control runs first. Those checks run on x86 and both ZX executors only. They
are separate from the successful calls used for timings and counts.

Run `python3 tests/benchmarks/coverage/android_ndk.py --posix --report website/site/assets/android-ndk-posix.json`
for the benchmark. Add `--moto` only in a coordinated device window. When
host and device slots differ, use the following commands in their respective
windows. Choose a new path for each capture. The first command checks the
phone output but cannot produce a coverage report. The second rebuilds the
ARM reference and checks the inventory, source, binary, harness, model, ABI
and sample count before comparing the recorded output to both executors.

```sh
python3 tests/benchmarks/coverage/android_ndk.py --posix --record-moto "$TMPDIR/ndk-arm-posix.json"
python3 tests/benchmarks/coverage/android_ndk.py --posix --use-moto "$TMPDIR/ndk-arm-posix.json" --report website/site/assets/android-ndk-posix.json
```

## Streams, options and descriptor settings

Run `npm run coverage:android-ndk -- --io` to compare the next group.
The stream checks use explicit buffers and inspect capacity, pending output,
read-ahead, pushback, purging, line flushing and error state. They read lines
with embedded zeros and lines spanning several refills. The allocation tests
check formatted lengths, contents and termination. The two exported purge
names are called separately. The locking check measures the reported policy
on a single thread. It does not measure synchronization between threads.

Option parsing uses controlled argument vectors, including clustered options,
missing arguments, ambiguity, reordering and reset. The diagnostic check
verifies whether output is emitted. Mount checks read a private fixture and
leave the device's mount table alone. Resolver checks compare error text.
Descriptor checks cover bit sets and Android owner tag encoding, type names
and sign extension. Terminal checks change in-memory settings only. They leave
real descriptors, terminal drivers and descriptor ownership untouched.

Run `python3 tests/benchmarks/coverage/android_ndk.py --io --report website/site/assets/android-ndk-io.json`
for matching evidence and timings. Use the same coordinated ARM options as
above with a separate capture file. The invalid-bound checks in
`ndk_checked_failures.py` also exercise negative descriptors, the upper limit
and short set sizes separately from these measurements.

## DNS records and seeded sequences

Run `npm run coverage:android-ndk -- --records` for the offline checks and
`python3 tests/benchmarks/coverage/android_ndk.py --records --report website/site/assets/android-ndk-records.json`
for their timings. Use a separate `--record-moto` file and the corresponding
`--use-moto` command when the phone and host windows are separate.

The DNS program exercises compressed and uncompressed names, escaped labels,
the 255-byte limit, packet flags, question and answer records, malformed
pointers and truncated sections. It makes no network requests. The 32-bit
NDK headers redirect `ns_*` calls to `__ns_*` exports. Each reference must
contain a call to the exact symbol for that ABI and a linked definition.
The report checks that spelling again when mapping results to inventory IDs.

The generator tests compare four consecutive draws for each seed, including
negative seeds, and check explicit state words, custom parameters and reset.
They check exact multiples of 2⁻⁴⁸ for floating-point results. They make no
claim about entropy or statistical quality.

## Special functions, locale and resolver behavior

Run `npm run coverage:android-ndk -- --special` and
`python3 tests/benchmarks/coverage/android_ndk.py --special --report website/site/assets/android-ndk-special.json`
for the Bessel, locale, signal and resolver program. Use its own coordinated
`--record-moto` and `--use-moto` files for the ARMv7 reference. The harness
fingerprints both the shared Bessel and byte conversion headers.

Bessel checks use independent high-precision values, order parity, signs,
zeros, infinities and domain errors. The locale checks cover all 55 language
items, active and duplicated handles, invalid selections and column counts.
Signal tables are read directly, including their empty slots. Resolver tests
cover syntax, aliases, ordered lookup, Base64 padding, exact printed bytes
and truncated names. DNS timestamps check the 2038 boundary using each
target's `time_t` width. The exported resolver interfaces absent from public
NDK headers use the signatures in [Bionic's resolver declarations](https://android.googlesource.com/platform/bionic/+/android-15.0.0_r1/libc/dns/include/resolv_private.h).
The program still needs an object reference, a linked definition and passing
execution for every inventory entry it claims.

## Explicit floating-point exceptions

Run `npm run coverage:android-ndk -- --traps` and
`python3 tests/benchmarks/coverage/android_ndk.py --traps --report website/site/assets/android-ndk-traps.json`
on x86. These checks exercise mask changes, repeated calls, saved and held
environments, `SIGFPE` delivery and return via `longjmp`. They use explicit
raises. They do not test implicit arithmetic exceptions. The pinned ARMv7
library rejects trap enablement. This program rejects phone options and leaves
the corresponding ARM entries untested in the full inventory.

## File actions, message catalogs, conversion and saved state

Run `npm run coverage:android-ndk -- --objects` for the behavior checks and
`python3 tests/benchmarks/coverage/android_ndk.py --objects --report website/site/assets/android-ndk-objects.json`
for the timed capture. Use a distinct `--record-moto` file with `--use-moto`
for a coordinated ARMv7 run. The capture fingerprints the shared text core.

The file action checks cover list lifetime, deferred paths and descriptor
validation. They never spawn a child or change the working directory. Android
catalog checks verify the failed open, original message pointer and close error.
The `iconv` program compares output bytes, offsets, counts, capacity, error codes
and resumption after partial conversions. The input set includes ASCII, UTF-8,
little- and big-endian UTF-16 and UTF-32, and `WCHAR_T`. The pinned encoder can
emit non-scalar sequences from wide input. The tests record those bytes without
weakening validation in the shared text core. Lossy suffix checks cover conversion
of valid input to ASCII. Malformed UTF-8 with a lossy suffix remains unverified.

The sequence checks interleave `rand` and `random`, verify `rand_r` state and
compare against an independent recurrence over six seeds. They suspend and
restore generators at every state-size boundary. Only the four newly exercised
exports receive new inventory entries. Previously tested calls retain their
original credit.

Run `python3 tests/coverage/compatibility/ndk_random_link.py` to check that
both include orders expose the C and math generators. Two C translation
units must share the libc sequence while the math generators retain their
own state. This regression check adds no inventory entries or timing samples.

## File reference checks

Run `python3 tests/coverage/compatibility/ndk_file_reference.py` to check the
pinned x86 and x86-64 Android libraries in an empty temporary directory. The
program checks paths, links, directory entries, descriptor ownership, shared
offsets, positioned and vector I/O, timestamps, error codes and cleanup.
It also exercises file allocation, hole punching, advice, synchronization and
terminal detection. Temporary file and directory checks verify permissions,
unique names, suffixes, descriptor flags, data and cleanup. These checks
leave the timed `--files` program and its results unchanged. Each invalid
bounds, mode or creation call runs separately and must match the
reference abort control. These reference checks produce no coverage entries
or benchmark samples. ARMv7 and executor measurements require separate runs.

## File ranges, transfers and ownership

Run `npm run coverage:android-ndk -- --storage` and
`python3 tests/benchmarks/coverage/android_ndk.py --storage --report website/site/assets/android-ndk-storage.json`.
The 47 exports have 299 checks per reference ABI. These include byte ranges,
zero filling and hole reads, offsets shared by duplicated descriptors, named
temporary files and directories, descriptor ownership and binary user
attributes. Names are generated from host randomness. Compare suffixes, permissions, uniqueness and the
created objects instead of comparing the generated names themselves.
Attribute tests distinguish missing and empty values, enforce creation and
replacement flags and follow inode lifetime through renames and unlinking.
Canonical paths check symlinks, missing components and cycles. Directory
exchanges preserve open handles and the current working directory. The
image supports `user.*` attributes. Host security labels and overlay
whiteout nodes are outside this scope.

The portable filesystem is private to the image. Synchronization makes no
claim about host disk persistence. Its resident files have no disk cache,
physical extents or terminal devices. The ownership checks cover successful
exchanges, disabled diagnostics and fatal misuse. The Android warning signal
and debugger integration are unverified. Run `ndk_file_failures.py` separately
for three fatal ownership violations and twelve rejected file operations on
both executors. No rejected operation adds a passing row or timing sample.

## Standard streams and exit

Run `npm run coverage:android-ndk -- --console` to compare wide stdout,
redirected diagnostics, legacy line reads and normal termination. Use
`python3 tests/benchmarks/coverage/android_ndk.py --console --report website/site/assets/android-ndk-console.json`
for the timed capture. The program keeps stdout wide-oriented, checks the
exact UTF-8 text and return counts, and calls `exit(0)` with two handlers.
Both handlers must write their markers in reverse registration order.
`perror` writes to a private file for byte comparison. The obsolete `gets`
probe only reads fixed files that fit entirely inside its destination.

Run `npm run coverage:android-ndk -- --quick` and
`python3 tests/benchmarks/coverage/android_ndk.py --quick --report website/site/assets/android-ndk-quick.json`.
The process registers both normal and quick handlers. The repeated quick
handlers write directly to the descriptor in reverse order. One invokes
`_exit(0)` to override the initial status and skip the remaining handlers.
The launcher requires both zero status and the exact marker sequence, with
no buffered text.

Run `python3 tests/coverage/compatibility/ndk_termination.py` separately to
compare normal return, `exit`, `_Exit`, `_exit`, `quick_exit` and `abort` in
child processes. Each case checks the exact status or signal, flushed bytes,
pending output and handler order. Tests against `/dev/full` check for a
failed descriptor write and a failed flush that sets the stream error until
it is cleared. These checks add no benchmark or coverage rows.

## Signal masks and nonlocal jumps

Run `npm run coverage:android-ndk -- --signals` for the behavior checks and
`python3 tests/benchmarks/coverage/android_ndk.py --signals --report website/site/assets/android-ndk-signals.json`
for the timed capture. Use the same `--signals` program with a separate
`--record-moto` file and pass that file to `--use-moto` for ARMv7.

The checks compare saved and pending masks, reserved bits, coalesced standard
signals, queued real-time signals, handler masks and recursive delivery. They
also check which nonlocal jumps restore a saved mask, including a jump from a
handler. Delivery is synchronous within one image. These checks do not cover
external signals, host threads or default process termination.

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --signal_stack`
for nine checks of `sigaltstack` and `pause` per x86 ABI. Seven checks
cover stack configuration, invalid replacements, local addresses in active
handlers, nested calls, guard bytes and reuse after `siglongjmp`. Two more
interrupt `pause` with and without `SA_RESTART`. Each run includes two
5 ms alarm waits and restores the stack, dispositions and masks before exit.
The reference-only command `python3 -B tests/coverage/compatibility/ndk_signal_stack.py`
also links ARMv7. Only the two x86 references count toward coverage.

Run `python3 tests/coverage/compatibility/ndk_jump_invalid.py` separately to
check normal returns and rejection of invalid `sigsetjmp` flags at the save
site on both x86 references, ZX and native. This adds no timing samples or
inventory entries.

## Image files and compression

Run `python3 tests/coverage/compatibility/ndk_file_reference.py` for Bionic
file operations and rejected calls. Run `ndk_fnmatch.py` separately for
138,624 comparisons across 32 flag combinations without adding coverage.
`ndk_file_link.py` checks file descriptors, signal masks, option parsing and
gzip handles across two C translation units. `ndk_zlib_reference.py` verifies calls into
the pinned static libz archives and independently decodes five zlib and four
gzip streams per x86 ABI. The standalone reference programs award no credit.

Run the comparison and benchmark commands above separately with `--files`,
`--zlib` and `--gzip`. For separate file measurements, `--fileops` and
`--linkmeta` partition `--files` by complete symbol. Together they execute
the same 425 checks for 106 exports. The Moto shell denied hard-link creation
in the private test directory. Keep `link`, `linkat`, `stat`, `stat64`,
`lstat` and `lstat64` untested there unless that entire program succeeds.
For `fstatat` and `fstatat64` with `AT_SYMLINK_NOFOLLOW`, the Moto reported
an 18-byte symlink size for a four-byte target returned by `readlinkat`.
The x86 references and image report four bytes. Keep the original exact
size assertion and report this physical difference separately.

File operations use the image-local filesystem, shared
across C translation units. Checks cover relative operations, directory
iteration, tree walks, filename matching, sorted glob expansion, timestamps, descriptor
offsets, access flags and bounded writes.
The compression checks cover seeded checksums, combination, buffer limits,
corrupt input, stored and compressed blocks, transparent and compressed file
I/O, seeking and concatenated members. The zlib reference uses the offset
width of the pinned archive. Compressed bytes can differ between encoders.
Pushback is tested after format detection. The i686 reference crashed when
pushing a byte immediately after opening a file, so that sequence is unverified.

## Readiness, clocks and caller identity

Run `npm run coverage:android-ndk -- --readiness` for the 56 exported calls
and 235 checks. Use `python3 tests/benchmarks/coverage/android_ndk.py --readiness --report website/site/assets/android-ndk-readiness.json`
for nine rotated rounds after one warmup. Timings include the requested waits.
The clock checks bracket live readings in the same clock domain and use a
monotonic lower bound for finite waits. The host supplies process, thread,
session, user and group identifiers. No test changes credentials or sets a clock.

Pipes, counters and signal queues live inside one synchronous image. Checks
cover duplicate handles, hangup, atomic writes, event counter saturation,
level and edge notifications, one-shot rearming, temporary signal masks,
standard signal coalescing and real-time signal queues. Infinite waits with
no pending event, external senders and nested epoll queues are unsupported.
The image consumes its own pending signals and leaves host dispositions alone.

Run `python3 tests/coverage/compatibility/ndk_readiness_reference.py` for
both x86 references and an ARMv7 link check. It also verifies three SIGABRT
terminations for undersized poll arrays. Run `python3 tests/coverage/compatibility/ndk_readiness_failures.py`
for the corresponding ZX and native rejections. These separate process checks
and link-only results add no coverage credit.

## Namespace reference checks

`python3 -B tests/coverage/compatibility/ndk_namespaces.py` runs 18 checks
for `unshare`, `setns`, `sethostname` and `setdomainname` on the two x86
Bionic targets. Worker threads separate descriptor tables and creation
masks. The probe checks the UTS namespace inode changes before any name
write. Only its own private namespaces are opened for reentry. Host and
domain name tests compare the two getters with `uname` up to and beyond
the 64-byte boundary. ARMv7 is link-only. No timed report is produced.

## Credential reference checks

`python3 -B tests/coverage/compatibility/ndk_credentials.py` checks 13 Bionic
exports in 37 cases. Each process maps only its own user and group in a
private namespace. It drops one effective capability, then clears both
words of all capability sets before testing the ID setters. Checks cover
current and unmapped IDs, unchanged real, effective and saved slots, the
previous filesystem ID and rejected supplementary group changes. These
checks run on both x86 targets and link ARMv7. They record no timings or
coverage and make no claim about switching between distinct mapped users.

## Single-thread synchronization

Run `python3 tests/coverage/compatibility/ndk_sync_reference.py` to compare
73 exports and 128 assertions on both x86 Bionic targets and check the ARMv7
link. Run `npm run coverage:android-ndk -- --sync` for executor comparison
and `python3 tests/benchmarks/coverage/android_ndk.py --sync --report website/site/assets/android-ndk-sync.json`
for the paired capture. Timings include real waits and 2,048 recursive
acquisitions and releases. The program checks deadlines, re-acquisition,
permit overflow, local values, one-time callbacks, ownership, spin locks,
readers and writers, thread identity and a single participant at a barrier.
The measurements do not exercise another thread, wakeups from a producer,
process-shared objects or destructors on thread exit. Deleting a local key
must not call its destructor.

## Child process reference checks

Run `python3 -B tests/coverage/compatibility/ndk_child_processes.py` to run
34 checks of 18 Bionic exports in a private PID namespace. Each successful
exec or spawn starts the probe itself in its temporary directory. It checks
argument order, an empty argument, environment inheritance and replacement,
PATH lookup, and descriptor redirection. Missing executables exercise both
`exec` errors and Bionic's child exit status 127 after a successful spawn.

The wait cases use pipes to hold children until the parent is ready. They
check exit status, resource accounting, selection by PID, nonblocking waits,
observation without reaping and repeated waits. The final cases distinguish
`fork` handler order from `_Fork` and `vfork` behavior. Only the two x86
references execute. The ARMv7 link contributes no coverage or timing.

## Process descriptor reference checks

Run `python3 -B tests/coverage/compatibility/ndk_rawchildren_reference.py`
for 17 LP32 checks in a private PID namespace. Each `__exit` case checks
the low eight status bits and bypass of registered cleanup in a single-threaded
child. `__waitid` checks child selection, status and identity, resource usage,
observation without reaping, final consumption and errors. The i686 reference
passed. ARMv7 linked only. No ZX or timing result is recorded.

Run `python3 -B tests/coverage/compatibility/ndk_pidfd.py` on a kernel that
supports `pidfd_open`, `pidfd_getfd` and `pidfd_send_signal`. The 12 cases
use the probe and its own children in a private PID namespace. They check
readiness at exit, close-on-exec, shared pipe reads and status flags, signal
sender identity, stale handles and invalid arguments. The tests require
permission to duplicate the child’s test pipe. An unavailable operation
fails the probe. This reference check runs on i686 and x86-64 and checks
the ARMv7 link. It does not publish a measurement.

## Unix descriptor passing

Run `python3 -B tests/coverage/compatibility/ndk_rights.py` to check `sendmsg`
and `recvmsg` with `SCM_RIGHTS` on streams, datagrams and sequenced packets.
The 30 cases exercise descriptor reuse, shared offsets, close-on-exec flags,
peeking, truncation, invalid descriptors and release of queued pipe writers.
Each socket type also passes a mapped memfd. The receiver can seal future
writes while the sender’s existing writable view remains usable.
The reference runs on i686 and x86-64 and checks the ARMv7 link. Both exports
already have socket measurements. These cases add no inventory credit.

## Worker thread reference checks

Run `python3 -B tests/coverage/compatibility/ndk_thread_lifecycle.py` to
exercise 11 POSIX and C11 exports in 22 cases on each x86 Bionic target.
The creator and worker exchange a counter under a mutex and condition
variable. The worker checks its kernel identity, stack bounds, thread-local
value and detach state. Explicit exit must run the cleanup handler before
the thread-local destructor. The destructor signals the final handoff even
for detached workers. Joins check the returned address or signed integer.

The ARMv7 binary is linked only. This command writes no benchmark report
and awards no coverage. ZX still lacks the worker and wait operations.

## Process state reference checks

`python3 -B tests/coverage/compatibility/ndk_process_state.py` runs 30 checks
for `getauxval`, `prctl` and `environ` on the two x86 Bionic targets and
links ARMv7. It compares the executable path with the device and inode of
`/proc/self/exe`, distinguishes a zero entry from a missing entry and
checks thread name changes through both `prctl` and pthreads. The nine
`--prctl` cases include a multibyte name cut at byte 15, a padded read
with a guard byte, null buffers and restoration of the original name. The
probe checks the inherited `ZIRAN_NDK_TEST=api35` entry and its `getenv`
pointer, then clears its environment before checking ownership, edits, removal
and null termination. It also exercises vector growth, preserving insertion
order on replacement and removing duplicate names after a caller edits an
assignment in place. The reference-only run earns no coverage credit.

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --environ --report website/site/assets/android-ndk-environ.json`
for the ten vector checks on each x86 ABI. The standalone C image imports
inherited assignments from the process service on first enumeration and
keeps changes local to the image. The tests compare `getenv` pointer identity,
caller-owned replacement arrays and `&environ` across vector growth. The
separate `ndk_file_link.py` test checks that two translation units share the
same vector. ARMv7 was linked only for this probe.

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --prctl --report website/site/assets/android-ndk-prctl.json`
for the timed thread name comparison. ZX and native matched all nine checks
on each x86 reference. This measures only `PR_GET_NAME` and `PR_SET_NAME`.
`getauxval` remains reference-only. Neither `prctl` nor `environ` has an ARM measurement.

## Scheduling changes

Run `python3 -B tests/coverage/compatibility/ndk_scheduling.py` with
at least two permitted CPUs and an initial nice value of 16 or lower.
The 24 checks for seven exports compare the
kernel and pthread views after normal policy changes and rejected priority
writes. The affinity test selects a CPU in the current mask and restores
the original mask. Two short-lived workers lower their own priority by one
step and check the creator's priority before exiting. Both x86 Bionic
targets run locally. ARMv7 is link-only. The reference run earns no credit.

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --schedset --report website/site/assets/android-ndk-schedset.json`
with at least two permitted CPUs and an initial nice value of 17 or lower.
ZX and native matched all 22 checks on each x86 target in fresh processes,
including independent readback after `nice` and `setpriority` lower the
calling thread's priority. The 44 cases verify seven exports per target.
The other two checks require worker creation and remain reference-only.

## Memory, descriptor and cookie streams

Run `python3 tests/coverage/compatibility/ndk_memstreams_reference.py` to
execute 77 checks for 13 exports on both x86 Bionic targets and check the
ARMv7 link. Use `npm run coverage:android-ndk -- --memstreams` to compare
ZX and native. Capture the matching timings with
`python3 tests/benchmarks/coverage/android_ndk.py --memstreams --report website/site/assets/android-ndk-memstreams.json`.

These checks exercise fixed buffer limits, growth, seeks, wide conversion
errors, shared offsets, descriptor lifetime, recursive stream locking on one
thread, formatting and callback failures. The wide stream checks require
Bionic's converted prefix and error state after a failed multibyte flush.
An ARM link alone contributes no execution results.

## Storage and readiness on different kernels

The complete `--storage` and `--readiness` programs remain available. For
separate timing use `--storeops` and `--storekernel` (35 and 12 exports),
then `--waitops` and `--pwait2` (54 and 2 exports). Each pair must reproduce
every case from the original, including the order of checks for each export.
A successful probe on one ABI gives no credit to a different ABI.

The Moto returned `ENOSYS` for `close_range` during descriptor ownership
checks. It rejected per-call vector append and hard link creation, and gave
different results for file advice, same-file copies and extended attributes.
Both `epoll_pwait2` groups also failed their ARMv7 postconditions. All 14
exports retain their complete tests in the kernel-specific programs.

## Pipe transfers and advisory locks

Run `python3 tests/coverage/compatibility/ndk_pipes_reference.py` for 81
checks on six Bionic exports on i686 and x86_64 and an ARMv7 link check.
Use `npm run coverage:android-ndk -- --pipes` for ZX and native. Record
`--filelocks` and `--splices` separately for the benchmark. The program compares bytes, offsets, short reads, nonblocking
errors, descriptor sharing and release on close. It exercises locks within
one process. It does not measure page pinning or interprocess contention.

## ARM atomic operations

The `armatomics` suite in `tests/benchmarks/coverage/android_lp32.py` calls
`__atomic_inc`, `__atomic_dec`, `__atomic_swap` and `__atomic_cmpxchg` in
ARMv7 Bionic. The static NDK archive still exports the four symbols after
removal of the C declarations. The guest uses `sys/atomics.h` and the C99
frontend's atomic builtins. Thirty checks exercise signed boundary values,
return conventions, comparison success and failure, adjacent words and
`errno` preservation. The program runs on one thread. It does not establish
inter-thread ordering. Use `--suite armatomics` with the physical capture
and comparison commands below, using a separate receipt for each suite.

## ARM memory helper reference

`python3 -B tests/coverage/compatibility/ndk_aeabi.py` verifies the link for
12 ARMv7 `__aeabi_mem*` exports. The default Clang link order selects the
same spellings from compiler-rt. The probe links the pinned `libc.a` first
and checks every object reference and its public `@@LIBC_N` definition in
`__aeabi.o`. The 336 cases check alignment, short tails, overlap, fill-byte
conversion and both buffer guards against the original byte patterns.
The physical ARMv7 reference passed all 336 cases. ZX, native and portable
matched the reference. The table times the Moto, ZX and native executions.

Use `python3 -B tests/benchmarks/coverage/android_lp32.py --suite aeabi`
with `--record-moto "$TMPDIR/aeabi-arm.json"` for the physical reference.
Use the same suite with `--use-moto "$TMPDIR/aeabi-arm.json"` to check
ZX, native and portable against that capture. Add
`--report website/site/assets/android-ndk-aeabi.json` for the timed host run only
after those checks pass. The driver rejects an x86 reference for this suite.
Only the ARMv7 inventory contains these versioned definitions.

## Timing separate reference groups

`tests/benchmarks/coverage/android_ndk.py` accepts `--ioctl`, `--ifrelease`,
`--logmask`, `--assertions` and `--cxxabi` as independent programs. Use one
flag per run. The socket, pipe, watch and signal partitions use `--socketops`
with `--listeners`, `--filelocks` with `--splices`, `--watchqueues` with
`--watchadd`, and `--sigdelivery` with `--processkill` in separate runs.
Replace a combined report only after both partitions preserve every measured
ABI, export and check. A saved `--record-moto` result must match the program,
observer, dependencies and reference binary when consumed by `--use-moto`.

When both x86 timings are already saved, pair a later physical run without
repeating the host benchmark. Use the host report and timing file from the
same run. For example, with the three `ioctl` inputs stored in `$TMPDIR`, run

```sh
python3 -B tests/benchmarks/coverage/android_ndk_pair.py ioctl \
  --host-report "$TMPDIR/ioctl-host.json" \
  --host-benchmark "$TMPDIR/ioctl-timings.json" \
  --use-moto "$TMPDIR/ioctl-arm.json" --output "$TMPDIR/ioctl-paired"
```

The output directory must be new. The driver rebuilds only the ARM reference
and verifies its identity against the receipt. It checks every original host
row and sample series before writing `report.json` and `benchmark.json`.
The LP32 and system library suites use their own drivers.

`tests/benchmarks/coverage/android-ndk-moto/` stores the ten physical captures
for the ARM memory helpers and nine paired static programs. Run
`python3 -B tests/benchmarks/coverage/test_android_ndk_pair.py` to check the
raw output, input and binary hashes, device details and all nine samples per
program against the recorded rows without connecting a phone.

## Socket and pipe reference groups

`python3 -B tests/coverage/compatibility/ndk_transport_reference.py` checks
four programs against both x86 static archives and verifies their ARMv7 links.
The programs preserve the exact case bodies and order for each export from
`--sockets` and `--pipes`. Report tests compare the new x86 rows with the
original aggregate results, preserving every argument and observed value.

| Program | Exports | Checks | Physical Moto observation |
| --- | ---: | ---: | --- |
| `socketops` | 22 | 128 | All passed |
| `listeners` | 1 | 3 | Datagram rejection differed |
| `filelocks` | 3 | 27 | All passed |
| `splices` | 3 | 54 | Invalid flags differed on all three exports |

The socket checks still set up real listening endpoints for connection and
accept tests. Only the three checks attributed to `listen` belong to
`listeners`. The invalid-flag results keep every `splice`, `tee` and
`vmsplice` check in `splices`. None of the four differing exports receives ARMv7 credit.

## Timer descriptors

Run `python3 tests/coverage/compatibility/ndk_timers_reference.py` to check
37 observations for three exports on both x86 Bionic targets and validate
the ARMv7 link. Use `npm run coverage:android-ndk -- --timers` for ZX and
native. Record timings with
`python3 tests/benchmarks/coverage/android_ndk.py --timers --report website/site/assets/android-ndk-timers.json`.

The program compares clock domains, descriptor flags, aliasing, disarming,
short reads, periodic overruns, invalid requests and wakeups through `poll`,
`select` and `epoll`. It compares timing bounds and expiration counts without
assuming identical wall-clock samples. The launch timings include the waits.

## Scoped finalizers

Run `python3 tests/coverage/compatibility/ndk_finalizers_reference.py` for
both x86 Bionic targets and the ARMv7 link check. Use
`npm run coverage:android-ndk -- --finalizers` for ZX and native and
`python3 tests/benchmarks/coverage/android_ndk.py --finalizers --report website/site/assets/android-ndk-finalizers.json`
for timings. The program passes two distinct library handles and checks the
exact byte sequence produced by reentrant finalization, new registrations
and mixed callback types. `_Exit` must override the pending exit status,
skip the oldest handler and leave pending output unflushed. No library is
loaded or unloaded in this test.

## Main-thread destructors

Run `python3 -B tests/coverage/compatibility/ndk_threadexit_reference.py`
for both x86 references and an ARMv7 link check. The `--threadexit` benchmark
compares the exact output `(X)BCAP` from `__cxa_thread_atexit_impl` with ZX
and native. Finalizing one library runs its process callback `X` while its
thread destructor stays pending. On return from main, `B` registers `C`,
then `C` runs before `A` sees its updated argument. Process callback `P` runs
last. The two x86 references and the physical Moto ARMv7 each passed four cases.
Worker-thread termination and the separate libc thread-exit callback remain unverified.

## Process names and environment changes

Run `python3 tests/coverage/compatibility/ndk_environment_reference.py` for
32 checks on seven exports on i686 and x86_64 and an ARMv7 link check. Use
`npm run coverage:android-ndk -- --environment` for ZX and native and
`python3 tests/benchmarks/coverage/android_ndk.py --environment --report website/site/assets/android-ndk-environment.json`
for timings. The program changes the process name and checks the exported
name pointer directly. It checks owned and borrowed storage, overwrite
rules, invalid keys, removal and reuse after clearing. It does not measure
enumeration of the host environment or propagation into subprocesses.

## Anonymous files

Run `python3 tests/coverage/compatibility/ndk_memfd_reference.py` to check
25 observations of `memfd_create` on both x86 Bionic targets and validate
the ARMv7 link. Use `npm run coverage:android-ndk -- --memfd` for ZX and
native. Record timings with
`python3 tests/benchmarks/coverage/android_ndk.py --memfd --report website/site/assets/android-ndk-memfd.json`.

The program checks name lengths, creation flags, inode independence, alias
lifetime, offsets, seal permanence and the effects of seals on writes,
allocation, truncation, modes and pipe transfers. Recent execution and
future-write seals require kernel support on the reference target.

## Local sockets

Run `python3 tests/coverage/compatibility/ndk_sockets_reference.py` for
131 checks across 23 exports on both x86 Bionic targets and an ARMv7 link.
Use `npm run coverage:android-ndk -- --sockets` for ZX and native. Measure
`--socketops` and `--listeners` separately with the benchmark driver.

The program uses unnamed pairs and automatically allocated abstract Unix
addresses. It checks bidirectional streams, datagrams, sequenced packets,
message vectors and batches, address lengths, socket options, descriptor
flags, connection queues, shutdown, polling and invalid calls. It exercises
control header traversal separately from message payloads. No external
service, DNS resolver or physical network is involved.

## Android accounts

Run `python3 tests/coverage/compatibility/ndk_accounts_reference.py` for
96 checks of 15 account and group exports on both x86 Bionic targets and
an ARMv7 link. Use `npm run coverage:android-ndk -- --accounts` for ZX and
native execution. Record timings with
`python3 tests/benchmarks/coverage/android_ndk.py --accounts --report website/site/assets/android-ndk-accounts.json`.

The built-in table uses the matching first 117 `getpwent` and `getgrent`
records from the pinned static Bionic archives, ending at `overflowuid`.
`python3 tests/coverage/compatibility/ndk_account_table.py` compares each
record and performs reentrant round trips without adding coverage credit.
Tests check selected system entries, application and storage group ranges,
name normalization, missing entries, aligned and unaligned caller buffers,
independent enumeration and primary group capacity. Shell checks require
an absolute path ending in `/sh` because the host and Android directories
differ. No host or vendor account file contents are part of the expected data.

## Numeric addresses

Run `python3 tests/coverage/compatibility/ndk_numeric_reference.py` for 37
checks on the two x86 Bionic targets and an ARMv7 link. Run
`npm run coverage:android-ndk -- --numeric` for ZX and native. To measure:
`python3 tests/benchmarks/coverage/android_ndk.py --numeric --report website/site/assets/android-ndk-numeric.json`.

Inputs cover IPv4 and IPv6, passive and loopback defaults, numeric scopes,
network byte order, canonical names, protocol selection, independent list
lifetime, invalid hints and output buffer boundaries. Tests require numeric
conversion and never perform DNS or service lookups.

## Built-in service records

Run `python3 tests/coverage/compatibility/ndk_services_reference.py` for
33 assertions on `getservbyname`, `getservbyport`, `getservent`, `setservent`
and `endservent`. This reference check executes the two pinned x86 Bionic
archives and verifies the ARMv7 link. It awards no coverage credit.

Both x86 references enumerate 545 records. They return aliases in the result
but match only primary names, distinguish protocol case, take ports in network
byte order and preserve the enumeration position across direct lookups.

Run `python3 tests/coverage/compatibility/ndk_service_table.py` to compare
all service records and 48 named resolution and formatting results with both
x86 Bionic references, ZX and native. The extra comparisons add no API credit.
Use `npm run coverage:android-ndk -- --services` for the five exported functions
and `python3 tests/benchmarks/coverage/android_ndk.py --services --report website/site/assets/android-ndk-services.json`
for timing. Coordinate Moto use before adding `--moto`.

## Diagnostic output and termination

`python3 -B tests/coverage/compatibility/ndk_syslog.py` checks `openlog`,
`closelog`, `syslog` and `vsyslog` in 46 cases on i686 and x86-64. It
captures descriptor 2 in a private unlinked file and checks exact bytes,
including the second copy from `LOG_PERROR`, final newlines, the 1,023-byte
message limit, tag lifetime, all eight priority masks and `errno`. These
expectations apply to static Bionic on Linux without Android logd. ARMv7
is linked only. Device log delivery, guest behavior and timing remain
unverified. This program is separate from the measured `setlogmask` cases.

`python3 tests/coverage/compatibility/ndk_diagnostics_reference.py` checks
16 exports in five programs on both pinned x86 Bionic targets and verifies
the ARMv7 links. These reference checks award no coverage credit.

The first program checks 44 results, including the exact bytes written to
redirected standard error, argument forwarding, custom prefixes, reporting
counts, duplicate source locations, resolver failures and signal messages.
`err`, `errx`, `verr` and `verrx` each run in their own process. Each test
requires the expected diagnostic, a cleanup marker from an `atexit` handler
and a successful exit. A return from the fatal call fails the test.

Run `python3 tests/coverage/compatibility/ndk_diagnostic_exit.py` to check
eight nonzero exits against the two x86 Bionic targets, ZX and native. This
checks stderr, status and normal cleanup independently of coverage credit.
Use `npm run coverage:android-ndk -- --diagnostics` and the separate `--err`,
`--errx`, `--verr` and `--verrx` probes for the measured comparisons.
Pass the same single flag to `python3 tests/benchmarks/coverage/android_ndk.py`
to time that program. Coordinate Moto use before adding `--moto`.

## Timezone objects and process state

Run `python3 tests/coverage/compatibility/ndk_zones_reference.py` to execute
40 checks of eight exports on the pinned i686 and x86-64 Bionic archives and
verify the ARMv7 link. The programs use explicit POSIX strings without an
installed Android timezone database. The checks cover invalid strings,
independent handle lifetime, fixed offsets, normalized calendar fields,
process timezone changes and the daylight flag and names.

A separate reference check records a difference for `1719792000` with
`EST5EDT,M3.2.0/2,M11.1.0/2`. The i686 archive reports EST at UTC−05:00 and
the x86-64 archive reports EDT at UTC−04:00. The common conversion tests
cover fixed offsets only. Neither reference program awards coverage credit.

`python3 tests/coverage/compatibility/ndk_zone_transitions.py` compares 61
calendar results with x86-64 Bionic, including both directions at the spring
and autumn transitions. `python3 tests/coverage/compatibility/ndk_zone_files.py`
checks 50 projections and inverse conversions against the host's timezone
files, including dates after 2038. These extra tests award no coverage credit.
Use `npm run coverage:android-ndk -- --zones` for the shared checks and
`python3 tests/benchmarks/coverage/android_ndk.py --zones --report website/site/assets/android-ndk-zones.json`
for timing. Coordinate Moto use before adding `--moto`.

## LP32 time64 and caller-owned path buffers

`python3 -B tests/benchmarks/coverage/android_lp32.py` checks the static i686
reference against ZX, native and portable output and verifies the ARMv7 link.
The 225 checks exercise all 11 `time64.h` exports, including calendar fields,
const inputs, shared and caller-owned buffers, negative seconds, the 2038
boundary, century leap rules and the LP32 seasonal transitions. The guest
adapter reuses the Gregorian and timezone routines in `time.h` and
`modules/time/tzif.h`. Its year mapping follows Android's
[time64 implementation](https://android.googlesource.com/platform/bionic/+/master/libc/bionic/time64.c).
The explicit transition tests use the pinned 32-bit Bionic archives. Neither
64-bit ABI exports this header's functions.

With the Moto free, add `--record-moto "$TMPDIR/time64-arm.json"` to collect
nine physical samples after warmup. Use `--use-moto "$TMPDIR/time64-arm.json"`
to compare both references without host timing. In a quiet host window add
`--report website/site/assets/android-ndk-time64.json` to measure i686, ZX and native
and save both reports. The driver verifies the header, archives, source,
executable, device and runner before accepting a separately recorded sample.

Select `--suite pathparts` with the same driver for the two LP32 `libgen.h`
exports `basename_r` and `dirname_r`. The 151 checks cover null paths and
size queries, slash handling, exact-fit and short buffers, untouched bytes,
input preservation and `ERANGE`. Use separate `pathparts-arm.json` and
`website/site/assets/android-ndk-pathparts.json` paths for this program.

## Calendar parsing

`python3 tests/coverage/compatibility/ndk_calendar_reference.py` runs 61
inputs each through `strptime` and `strptime_l` under `TZ=UTC0`. It checks
the first unconsumed byte, all calendar fields, weekday and ordinal day,
zone name and offset, and partial field changes on failure. Android's header
redirects `strptime_l` to `strptime`, so the probe names the locale symbol
explicitly and checks both ELF references. The two pinned x86 archives run
locally. ARMv7 is linked only. The reference test awards no coverage credit.

Use `npm run coverage:android-ndk -- --calendar` for the shared checks and
`python3 tests/benchmarks/coverage/android_ndk.py --calendar --report website/site/assets/android-ndk-calendar.json`
for timing. Coordinate Moto use before adding `--moto`.

## Basic and extended regular expressions

`python3 tests/coverage/compatibility/ndk_regex_reference.py` runs 118 checks
of `regcomp`, `regexec`, `regerror` and `regfree` on both pinned x86 Bionic
archives and checks the ARMv7 link. This gives no coverage credit. The suite
compares byte ranges, longest matches, repeated and unmatched subgroups,
embedded zeros, C locale classes, word boundaries, invalid patterns, error
buffer sizes and reuse after release. `regfree` must invalidate the expression.
The private pointer value after release is outside the API contract.

The C99 adapter targets the r28c BSD `regex.h` interface and uses the SDK's
BSD-3-Clause `modules/text/regex.h` byte engine. Bionic's BSD matcher and the
bundled BSD-licensed PCRE2 10.49 POSIX wrapper were checked for comparison.
PCRE2's wrapper uses its 8-bit library and Perl syntax. The existing text
engine runs directly in ZX, shares its parser, stack and step limit with
Python and formulas, and can select longest matches per search. Syntax
conversion and Bionic diagnostics stay in the C adapter.

Use `npm run coverage:android-ndk -- --regex` for the shared comparison and
`python3 tests/benchmarks/coverage/android_ndk.py --regex --report website/site/assets/android-ndk-regex.json`
for timing. Coordinate Moto use before adding `--moto`.

## Incremental decompression

`npm run coverage:android-ndk -- --inflate` compares 18 exports and 116
postconditions, including one-byte input and output buffers, stored, fixed
and dynamic blocks, zlib and gzip detection, bounded gzip metadata, partial
match copies and dictionary state. Malformed inputs check error messages,
checksum validation and synchronization across a split full flush marker.
Use `python3 tests/benchmarks/coverage/android_ndk.py --inflate --report website/site/assets/android-ndk-inflate.json`
for timing. Coordinate Moto use before adding `--moto`.

## Streaming compression

`python3 tests/coverage/compatibility/ndk_deflate_reference.py` checks 17
exports and 154 postconditions against both pinned x86 libz archives. It
also decodes 22 encoded streams per x86 ABI independently, including raw,
zlib and gzip framing, flush modes and preset history. It checks the ARMv7
link and awards no coverage credit.

Use `npm run coverage:android-ndk -- --deflate` to compare stream counters,
allocation, parameter changes, checksums, dictionaries, resets, copies,
output limits and decoded payloads across implementations. The checks allow
different valid block layouts. Use
`python3 tests/benchmarks/coverage/android_ndk.py --deflate --report website/site/assets/android-ndk-deflate.json`
for timing. Coordinate Moto use before adding `--moto`.

## DEFLATE block encoding

`python3 tests/coverage/compatibility/ndk_zlib_reference.py` also checks all
six exported `_tr_*` routines on the two pinned x86 archives and verifies the
ARMv7 link. The 102 checks use raw streams allocated by `deflateInit2` and
observe state through `deflatePending` and `deflate`. They cover partial
bytes, empty blocks, resets, independent stream copies, symbol buffer limits,
literal and match codes, and stored, fixed and dynamic blocks. Decoding checks
the full payload and the byte after the output. Reference checks alone earn
no credit.

Use `npm run coverage:android-ndk -- --trees` to compare ZX and native output
with the pinned archives. For timings, run
`python3 tests/benchmarks/coverage/android_ndk.py --trees --report website/site/assets/android-ndk-trees.json`.
Coordinate Moto access before adding `--moto`.

## Callback decompression

`python3 tests/coverage/compatibility/ndk_zlib_reference.py` includes 37
checks of `inflateBackInit_`, `inflateBack` and `inflateBackEnd` on both
pinned x86 libz archives and checks the ARMv7 link. It awards no credit.

Stored, fixed and dynamic blocks exercise caller-owned windows, split input,
bytes left after the final block, callback failures and reuse. The tests
check the output buffer address, every emitted byte and each chunk length
through the output callback. The Android fast decoder also uses `avail_out`
as internal scratch space. Callback callers receive unused input through
`next_in` and `avail_in` and output through their callback.

Use `npm run coverage:android-ndk -- --back` for the shared checks and
`python3 tests/benchmarks/coverage/android_ndk.py --back --report website/site/assets/android-ndk-back.json`
for timing. Coordinate Moto use before adding `--moto`.

## Temporary names, IPC keys and priority limits

Run `python3 tests/coverage/compatibility/ndk_filenames_reference.py` to check
`mktemp`, `tempnam`, `ftok`, `sched_get_priority_min` and `sched_get_priority_max`
against both pinned x86 Bionic archives. The test checks the ARMv7 link only.
It awards no coverage credit.

Name checks validate the prefix, randomized suffix length and alphabet, error
codes, directory selection and absence of a created file. They never open a
randomly generated path. IPC key checks derive expectations from the file's
own device and inode numbers and compare a symbolic link with its target.
Priority checks read policy limits without changing the scheduler.

Run `npm run coverage:android-ndk -- --filenames` or use `--priorities`.
For timing, pass the same flag to `python3 tests/benchmarks/coverage/android_ndk.py`
with `--report website/site/assets/android-ndk-filenames.json` or
`--report website/site/assets/android-ndk-priorities.json` respectively. Coordinate
Moto use before adding `--moto`.

## Entropy and resolver IDs

`python3 tests/coverage/compatibility/ndk_entropy_reference.py` executes
46 checks of six exports on both pinned x86 Bionic archives and verifies
the ARMv7 link only. This standalone check awards no coverage credit.

The probe checks bounds, guard bytes, invalid flags, error codes, independent
draws and isolation from `rand`. The first 512 resolver IDs must be distinct
and have their high bit set. The two archives can leave different values in
`errno` on the first successful `res_randomid` call. Only the returned ID is
compared there. The probe records no random bytes and makes no claim about
statistical quality or the security of a random source.

`python3 tests/coverage/compatibility/ndk_entropy_epochs.py` checks 60,001
resolver IDs per backend across two group boundaries without awarding credit.
Run `npm run coverage:android-ndk -- --entropy` for all 46 checks. For timing,
use `python3 tests/benchmarks/coverage/android_ndk.py --randomdraws --report website/site/assets/android-ndk-randomdraws.json`
and `python3 tests/benchmarks/coverage/android_ndk.py --randomflags --report website/site/assets/android-ndk-randomflags.json`.
The first program covers 29 checks of five exports. The second keeps all 17
`getrandom` checks together. On the Moto, 32-byte requests failed with
`GRND_RANDOM | GRND_NONBLOCK`, `GRND_INSECURE` and
`GRND_INSECURE | GRND_NONBLOCK` during the initial comparison. Repeated
launches produced inconsistent results. Only the two x86 ABIs receive
`getrandom` credit and timings. Neither program changes any inputs or
assertions. Coordinate Moto use before adding `--moto`.

## Android system C++ ABI

`--cxxabi` compares 61 checks for 13 exports with the pinned system
`libstdc++.a`. The linker must trace every reference to the probe object
and every definition to that archive. The allocation signatures use `j`
for 32-bit sizes and `m` for 64-bit sizes. The checks exercise independent
allocations, impossible nothrow requests, the nothrow tag, and guard retry
and completion. Bionic can change `errno` when it first maps a size class.
The probe checks storage on first use and `errno` on reuse. It intercepts
`free` and forwards it to the allocator to verify the exact pointer and
call count. A pure virtual call must print its diagnostic and terminate with
`SIGABRT` without running the normal exit handler. A separate process
observes the signal. On ARMv7 the parent runs on the device so that ADB
cannot conflate normal exit 134 with `SIGABRT`. The checks do not cover
exception handling or concurrent initialization.

## Shell command status

`--system` checks 16 raw wait statuses from Bionic `system`. The commands
use shell builtins, including a subshell, conditionals and arithmetic.
Three shells signal themselves to distinguish `SIGHUP`, `SIGKILL` and
`SIGTERM` from normal exits with codes 129, 137 and 143. Run
`ZIRAN_ROOT=$PWD python3 -B tests/coverage/compatibility/ndk_system.py`
to compare the static i686 and x86-64 references using the host shell
with ZX, native and Node portable on Linux. All five passed 16 checks.
The separate timed run covers both x86 ABIs, ZX and native. Reproduce it with
`python3 -B tests/benchmarks/coverage/android_ndk.py --system --report website/site/assets/android-ndk-system.json`.
The portable check is untimed. On the Moto, 14 of 16 checks passed. A
separate diagnostic appended `exit 66` after each self-signal to detect a
shell that continued execution. For `SIGHUP` and `SIGTERM` the phone returned
raw wait statuses 33024 and 36608 (normal exits 129 and 143). The x86-64
reference returned 1 and 15 (signal termination). `SIGKILL` matched. The
ARMv7 run earned no credit and its timings were rejected.

## Command stream references

`python3 -B tests/coverage/compatibility/ndk_command_streams.py` checks 15
outcomes for `popen` and `pclose` with fixed shell builtins. Cases include
binary output, line input, bidirectional streams, descriptor exhaustion,
close-on-exec, buffered writes, wait statuses and two concurrent streams.
When the caller reaps the child first, both pinned x86 implementations
close the stream and return zero with `errno` set to `ECHILD`. These results
describe the static Bionic archives with the host shell. ARMv7 was linked
only. ZX lacks `sys/wait.h` and command streams, so these reference checks
remain outside timed coverage.

## Private memory mappings

`--mappings` runs 56 checks on `mmap`, `mmap64`, `munmap`, `mremap`,
`msync`, `madvise` and `posix_madvise`. The checks compare private
read-write anonymous and file mappings, including retained inodes,
page rounding, holes, growth, relocation, discard and error reporting.
They do not test shared mappings or access to unmapped or protected bytes.

## Shared file mappings and vector transfers

Run `python3 -B tests/coverage/compatibility/ndk_memfd_views.py` to check 16
shared mapping cases. They compare writes through two views and a descriptor,
partial pages, shrink and regrowth, write seals and permission changes.
Writes beyond EOF in a mapped partial page become readable when the file
grows. Truncation to the current size or a smaller size clears the suffix.

Run `python3 -B tests/coverage/compatibility/ndk_self_vectors.py` to check
`process_vm_readv` and `process_vm_writev` within the calling process. Each
function has 31 cases covering uneven vector lengths, overlapping tables,
the vector count limit, missing buffers, page protection, shared aliases and
file truncation. Each short transfer must preserve all untouched bytes.

Both commands use the static i686 and x86-64 Bionic references and check the
ARMv7 link. They run without the phone and publish no measurements. Neither
program transfers data to or from a different process.

Use `python3 -B tests/benchmarks/coverage/android_ndk.py --self_vectors`
for the timed comparison with ZX and native. The report covers only the two
vector functions. Mapping, protection and descriptor calls prepare the test
and earn no extra credit. Pair a separately reserved ARMv7 measurement with
`--record-moto` and `--use-moto` using the same probe and harness inputs.

## Stack trace references

`python3 -B tests/coverage/compatibility/ndk_execinfo.py` checks `backtrace`,
`backtrace_symbols` and `backtrace_symbols_fd` against the static API 35
Bionic archives. It verifies truncation with guard slots, counts extra live
recursive frames and checks address order and duplicates against the actual
captured pointers. The descriptor must receive one line per address and
remain open. The linker must resolve the three calls from libc, `dladdr`
from libdl and `_Unwind_Backtrace` from the pinned unwinder. The static
address format does not establish dynamic symbol or source line resolution.
Both x86 references passed all 13 checks. ARMv7 linked only. The ZX compiler
lacks `execinfo.h`, so these checks contribute no timings or coverage.

`python3 -B tests/coverage/compatibility/ndk_unwind.py` exercises nine
unwinder functions in the pinned `libunwind.a`. It checks the stop code and
visitor count at depths 1, 3 and 9, compares instruction pointers and region
starts with live recursive calls, and checks frame addresses, enclosing
functions and the absence of exception tables in plain C frames. A foreign
exception must return unhandled and invoke its cleanup exactly once on deletion.
The ARMv7 object must reference the exported `_Unwind_GetIP` even though the
header also provides an inline implementation. Both x86 ABIs passed 23 checks
each. ARMv7 linked only. ZX lacks `unwind.h`, so these reference checks add
no timings or coverage.

## Heap accounting references

`python3 -B tests/coverage/compatibility/ndk_heap.py` runs 22 checks for
`malloc_usable_size`, `mallinfo`, `malloc_info` and `mallopt` in the pinned
static Bionic allocator. The checks compare exact requested sizes, live
and mapped byte changes and Scudo XML counts through resize and release.
After disabling automatic decay, the probe frees 120 of 128 blocks, forces
a purge and queries page residency with `mincore`. At least one released
page must leave memory and all eight retained blocks must stay intact.
Both x86 references passed. ARMv7 was linked only. ZX compilation stops
at `malloc_info`. The combined heap program earns no coverage credit.

`python3 -B tests/coverage/compatibility/ndk_usable.py` isolates all 16
`malloc_usable_size` checks from that reference program. They cover zero
lengths, aligned storage, exact sizes after shrinking or growing, independent
allocations in one size class and preservation of the original allocation
after `reallocarray` rejects an overflow. ARMv7 linked only.

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --usable --report website/site/assets/android-ndk-usable.json`
to compare the same 16 cases with static i686 and x86-64 Bionic. ZX and native
matched both references in all nine timed rounds. The paired ARMv7 run
on the physical Moto matched the same 16 cases and preserved every original
host timing. ARM64 and allocator statistics remain unverified.

## LP32 descriptor controls

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawfds`
to compare 45 checks on i686 with ZX, native and portable. The `__fcntl64`
cases cover integer arguments, duplication, per-descriptor flags and shared
file status flags. Record locking is outside this suite. The `__ioctl` cases
check queued bytes on pipes and sockets, nonblocking mode, close-on-exec
and error handling. Both i686 and physical ARMv7 matched all 45 checks in
nine measured rounds after the warmup.

## LP32 readiness calls

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawwaits`
to compare `__ppoll`, `__pselect6` and `__epoll_pwait` on i686 with ZX,
native and portable. The 39 checks cover eight-byte signal masks, rejected
sizes, null masks, interruption and mask restoration, ready descriptors,
one-shot events and error handling. The direct poll and select calls write
back remaining time. A monotonic clock verifies that expired waits lasted
at least as long as requested. The paired run matched all 39 checks on
both i686 and physical ARMv7 across nine measured rounds.

## LP32 kernel timer references

Run `python3 -B tests/coverage/compatibility/ndk_rawtimers_reference.py` to
execute 49 checks against the pinned i686 archive and verify the ARMv7 link.
The five `__timer_*` exports take integer kernel IDs. The cases cover the
same five clocks and 38 scenarios as the public timer suite, plus negative
and deleted IDs, output guard words and null time arguments. On i686 a null
input to `__timer_settime` returns `EINVAL`, while a null output from
`__timer_gettime` returns `EFAULT`. In each case the timer remains usable.
The paired `android_lp32.py --suite rawtimers` run passed all 49 cases on
both i686 and the physical ARMv7 Moto. The portable Linux host reads live
clocks for `SIGEV_NONE` and computes remaining time when queried. The C99
frontend keeps integer IDs separate from the public timer pointers.
Signal delivery and thread notifications remain outside this measurement.

## LP32 mutex and condition variable timeouts

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite lp32locks`
to compare four legacy Bionic exports with ZX, portable and native on i686.
The 22 checks cover a free, held, recursive and error-checking mutex, plus
condition variables initialized with either clock. They check elapsed time,
reacquisition, unchanged inputs and errno. The mutex timeout returns `EBUSY`.
The absolute monotonic, relative and millisecond condition waits return
`ETIMEDOUT` on expiry. Both i686 and physical ARMv7 passed all 22 checks.
Other-thread wakeups remain untested.

## LP32 CPU affinity

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawaffinity`
to compare `__sched_getaffinity` with the public wrapper. The 14 checks read
the current thread and process masks, test the exact kernel length and short
buffers, and verify errors and guard bytes. The raw call returns the length
and preserves the unused tail. The public API returns zero and clears it.
The paired i686 and physical ARMv7 run passed all 28 checks.

## i686 file advice

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawadvice`
to compare all six advice values, 64-bit offsets and lengths, invalid
arguments, closed descriptors and pipe ends. The 20 checks also verify
errno, file position, contents and guard bytes. Only i686 exports the raw
`__fadvise64` entry in the pinned inventory. It returns −1 on error and sets
errno. The public POSIX function returns the error number directly.

## LP32 processor and NUMA node

Run `python3 -B tests/coverage/compatibility/ndk_rawcpu_reference.py` to
check the eight combinations of CPU, NUMA node and legacy cache pointers
for `__getcpu`. The current CPU must belong to the thread’s affinity mask.
The checks also verify output guard words, errno and the untouched cache.
The paired `android_lp32.py --suite rawcpu` benchmark passed all 16 checks
on i686 and physical ARMv7. The Linux native host obtains both outputs in
one `getcpu` call. The portable Linux host reads the current CPU from procfs
and its NUMA topology from sysfs. It reports `ENOSYS` if topology is unavailable.

## LP32 signal actions and page offsets

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawactions`
for 39 checks of `__sigaction` and `__rt_sigaction`. The C99 adapter keeps
legacy masks to one word and accepts eight bytes for the full mask. Both
raw calls preserve reserved bits and clear `SIGKILL` and `SIGSTOP`. Tests
inspect prior actions, replacement across mask widths, failed setters and
restoration. They do not establish a native signal frame ABI.

Select `--suite rawmapping` for 11 checks of `__mmap2`. The adapter converts
4096-byte offset units into a wide byte offset before calling `mmap64`.
The checks cover private copies, file position, edits after closing the
file, discarding private edits, anonymous pages and invalid calls.

Both programs matched the i686 and physical ARMv7 references on ZX and
native across nine timed rounds. The portable comparison was untimed.

## LP32 local sockets

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawsockets`
to compare `__socket` and `__connect` on i686 with ZX, native and portable.
The 34 checks cover descriptor flags, socket type, rejected arguments,
connection errors, two-way stream and sequenced-packet traffic, and datagram
connection and disconnection. The program uses automatically bound abstract
AF_UNIX addresses within one process. It makes no Internet connections.
Types 11 and 15 fail with `EINVAL` on both reference kernels. For type zero,
both `socket` and `__socket` returned `EACCES` on the Android 9 Moto (4.9.117+)
and `ESOCKTNOSUPPORT` on the i686 Linux reference. The two references disagree,
so all 19 `__socket` checks stay outside the paired report.
Use `--suite rawcreate` for the complete creation group, including type zero.

Use `--suite rawconnect` to run all 15 `__connect` checks independently.
The driver preserves every original argument, assertion and call in order.
All 15 passed on i686 and the physical ARMv7 Moto, matching ZX and native.
The paired report records 30 checks across the two exports. The portable
executor also passed the separate untimed comparison.

## LP32 raw signal calls

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawsignals`
to compare 44 checks on i686 with ZX, native and portable. The paired run
matched all 44 cases on both i686 and physical ARMv7 across nine rounds.

`__rt_sigprocmask` accepts reserved bits without the public Bionic mask
filter and excludes SIGKILL and SIGSTOP. `__rt_sigpending` writes only the
requested bytes for short reads. `__rt_sigtimedwait` checks sender identity,
coalescing of standard signals, queued real-time signals and invalid timeouts.
`__rt_sigsuspend` restores the caller’s mask after an interrupted wait.
All signals originate inside the test process.

## LP32 process and file calls

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite rawcalls`
for the i686 comparison with ZX, native and portable. The paired benchmark
includes all 40 checks on each of i686 and physical ARMv7. Both static
executables contain the seven LP32 symbols called by the reference object.

`__getpid` checks live process identity. `__getcwd` returns a byte count
including the terminator and checks size before writing. `__getpriority`
returns 20 minus the nice value for a thread, process group or real user.
`__openat` resolves relative paths against a directory descriptor.
`__llseek` combines signed high and unsigned low words. A failed store to
a null result pointer leaves the successful change of position in place.
`__statfs64` and `__fstatfs64` check the supplied structure size, preserve
buffers on failure and read live volume statistics on success. The tests
compare C behavior using each target’s own structure layout.

## LP32 page-aligned allocations

Run `python3 -B tests/benchmarks/coverage/android_lp32.py --suite pagealloc`
to check `valloc` and `pvalloc`. Both symbols are exported by the LP32
Bionic archives and absent from the r28c public header. The reference
program declares their signatures and requires direct calls in the object
and definitions in the linked static executable.

All 20 checks passed on i686 and the physical Moto ARMv7. ZX, native
and portable agreed with both references. These checks verify page
alignment, writable endpoints, exact lengths across page boundaries,
preservation during growth and `ENOMEM` on overflow. `valloc(0)` has zero
usable bytes. `pvalloc(0)` has one page. The paired benchmark counts 40 cases
and four versioned entries. It uses static API 35 code on the API 28 Moto.

## Page protection and locking

`--pages` runs 34 checks for `mincore`, `mprotect`, `mlock`, `mlock2`,
`munlock`, `mlockall` and `munlockall`. The Bionic references require
on-fault locking and a lock allowance of at least three pages. The program
uses private anonymous mappings. It checks page residency after sparse
writes, reads, cross-page string scans, bulk copies and discard. Direct
accesses catch `SIGSEGV` and return with `siglongjmp`. Pipe transfers
check `EFAULT` at both ends of a protected page. Tests distinguish locks
from residency, including partial unlocks, holes, immediate and on-fault
future locks, and cancellation. Image locks do not pin host memory.
Both x86 references, ZX, portable and native passed. ARMv7 was linked only.

## Process interval timers

`--intervals` runs 47 checks on `getitimer`, `setitimer` and `alarm`.
These cover all three clocks, simultaneous arming, aliased old and new
values, invalid values, cancellation, fractional seconds and blocked
one-shot and periodic `SIGALRM` delivery. The checks consume signals and
restore the mask before exit. No asynchronous preemption is claimed.

## Login names and records

`--logins` checks 30 outcomes for `getlogin`, `getlogin_r` and the five
Android `utmp` database calls. It checks the account selected for the real
UID, aliasing, copy lifetime, bounded writes and the exact documented
no-record outcomes, including `errno` and a byte comparison of the caller's
record after a rejected write. No host login records are created or edited.
The pinned static library may warn when Linux account names lack the
Android system partition prefix.

## Hosts database

`--hostfile` checks 46 outcomes across five calls. It covers missing
files, comments, malformed lines, rewind and close, IPv4 and IPv6 records,
aliases, invalid lengths and families, and storage on both sides of the
exact size required by `gethostbyaddr_r`, including the storage needed
for earlier entries of the same family. The static reference requires
Linux user namespaces. It enters a new namespace and changes its root to
the fresh test directory before creating `system/etc/hosts`. The ZX image
uses its own filesystem. Both remove the fixture after every case. These
checks exercise local records only, with no network queries or changes
to the host database.

## Named semaphore errors

`--namedsem` checks 20 results from the Android named semaphore calls.
They cover ordinary and malformed names, create and exclusive flags, the
exact null failure sentinel, `errno` and the permit count of an unnamed
semaphore after a rejected close. The measured behavior is the Android
error contract. No named object is created.

## Resource limit changes

`--limits` checks 68 results. Both widths query all 16 resources using
PID zero and the process ID. The probe changes only its own descriptor
limit. It checks the old value returned by an exchange, use of the same
buffer for input and output, invalid pairs, agreement between widths,
`sysconf`, allocation below the new ceiling and continued access to
existing descriptors above it. It restores the original soft limit after
each change.

## Private Android properties

`--properties` verifies 81 results for eleven Bionic exports. Each static
reference maps its own user in a new user namespace and enters a private
root before creating the Android property metadata. The root has one
string context. Bionic creates the actual area and serial files. On
Linux, Bionic reports the two rejected SELinux labels. The fixture
requires an empty area, all nine insertions, stable handles and successful
cleanup. Neither initialization nor the Android service is credited.

The checks cover exact and missing keys, prefix ordering, handles after
insertion, empty and long values, legacy truncation, updates inside a
read callback, area and per-key serials, stale waits and timeout behavior.
The API level checks read a missing key, insert it, then change the
value through valid and malformed strings and back to an empty string.
The device property service is never contacted.

## Interface list ownership

`python3 -B tests/coverage/compatibility/ndk_ifrelease_reference.py` runs 16
checks for `if_freenameindex` and `freeifaddrs` on the pinned i686 and x86-64
archives and verifies the ARMv7 link. Only the timed `--ifrelease` program
contributes coverage for the two deallocators.
The linker must resolve both calls from the pinned `libc.a`. A wrapper records
freed addresses and forwards calls to the real allocator. Bionic frees each
address node and each interface name separately. The image owns one contiguous
allocation per snapshot. Both must release all owned allocations exactly once,
preserve `errno` and leave independent snapshots usable in either release order.
No names or addresses are written to the report.

## Offline resolver state

`--resstate` checks 80 results for six Bionic exports. The reference uses
a resolver-owned allocation and the configuration prefix of the pinned
Bionic resolver ABI. The cases reinitialize a modified state, compare
queries built under all four combinations of recursion and DNSSEC, check
packet boundaries and vary the server family, port and address. Both
alias lookups see a real `HOSTALIASES` file. No query is transmitted.

## Bionic library state

`--codetables` reads both Android libz encoder tables. It compares every
length from 3 to 258 and every distance from 1 to 32,768 against the
symbol boundaries in RFC 1951, including the special last length and
the two unused slots. Link traces must resolve both data exports from
the pinned static archive. No internal tree functions receive credit.

`--volumes` compares 56 checks for `statfs`, `statvfs`, their descriptor
forms and all four `64` variants. Successful reads must agree on stable
mount attributes and report consistent space counters. The program checks
open files after unlink, duplicate descriptors after close, directory
handles and symlink traversal. It checks both `errno` and untouched output
storage for invalid descriptors, missing paths, loops and long names.
The ZX image stores files in memory. It reports backing memory in pages
from one system sample, with no separate inode quota. Free space varies
between calls. No host filesystem, disk capacity or binary layout is inferred.

`--libstate` checks 42 results for two data exports and one function.
The reference reads the EOF slot and every byte mask in `_ctype_`.
It checks each address in `__sF` against the public handles before
using the streams, then checks descriptors, locking and byte pushback.
The sizes of the pinned `__sF` arrays give a stride of 84 bytes on LP32
and 152 bytes on LP64. The image indexes its own `FILE` array directly.
Yield checks compare thread identity, scheduler policy, `errno` and
thread-specific storage. They do not assume another thread ran.

## Semaphore operations

`--semops` runs 39 checks for `semget`, `semop` and `semtimedop` in the
same isolated namespaces as the message tests. It verifies lookup, exact
values, repeated indices, batch atomicity, overflow, undo adjustments and
elapsed time on expiry. The pinned IA32 reference returned `EINVAL` on
`semctl` reads and removal. The i686 `semctl` entry remains unverified.

Run `ZIRAN_ROOT=$PWD python3 -B tests/coverage/compatibility/ndk_semctl.py`
to compare 36 `semctl` checks. Bionic runs in private user, PID and IPC
namespaces with mapped IDs and drops namespace capabilities to enforce
permissions. The checks cover setter limits, array bounds, rollback,
undo adjustments, permissions, null buffers, timestamps, process IDs,
removal and key reuse. The pinned x86-64 reference passed all 36. On i686
only six error cases passed. The script lists the differences and verifies
the ARMv7 link. ZX, native and Node portable each passed all 36 controls
and all 39 semaphore operation checks on Linux. The image owns one process
and a private IPC namespace. These checks do not measure interprocess
contention or record timings.

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --semctl --report website/site/assets/android-ndk-semctl.json`
for the timed comparison. ZX and native matched all 36 checks on x86-64.
The i686 diagnostic retains all 36 outcomes, including the 30 failed
reference checks. The report credits only the x86-64 entry.

## Message queues

`--messages` runs 37 checks for `msgget`, `msgsnd` and `msgrcv`. Each
static Bionic launch creates private user and IPC namespaces before
creating any queues. That setup is included in the reference time. The
checks include queue separation, exclusive key lookup, binary payloads,
capacity, truncation, `MSG_COPY`, `MSG_EXCEPT` and negative selectors.
The pinned IA32 wrapper sets `IPC_64` on `msgctl`. The test host rejected
its `IPC_SET` and `IPC_RMID` with `EINVAL` while x86-64 succeeded. No
i686 `msgctl` entry or Android OS service behavior is credited. These references
are restricted to Linux hosts with unprivileged user and IPC namespaces.

Run `python3 -B tests/coverage/compatibility/ndk_msgctl.py` to inspect the
24 queue-control checks. Each Bionic launch creates a private IPC namespace
and maps the caller's own user and group IDs so that `IPC_SET` can update
the queue. Cases check metadata, sender and receiver IDs, permission changes,
capacity limits, removal, stale handles and key reuse. The x86-64 reference,
ZX and native passed 24 of 24. The i686 reference passed 4 of 24. This
untimed comparison prints the differing cases and awards no inventory credit.

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --msgctl --report website/site/assets/android-ndk-msgctl.json`
for the timed comparison. It verifies the x86-64 entry and preserves all
24 i686 outcomes separately. Both control programs run both static references
on every round. Any change to the known i686 failure pattern stops the run
unless all checks pass. Failed references receive no timing or coverage credit.
The same ZX and native results must match every valid reference.

## System V shared memory

Run `python3 -B tests/benchmarks/coverage/android_ndk.py --segments` for the
31 creation, attachment and detach checks per x86 ABI. Use `--shmctl` for
11 controls. Both programs measure ZX and native execution against pinned
Bionic. The Bionic timings include private namespace creation, mapping the
caller's user and group IDs and dropping namespace privileges. To inspect
all 42 reference checks without timing, run
`python3 -B tests/coverage/compatibility/ndk_shm.py`.

To check the same 42 cases on ZX, native and the Linux Node runner, run
`PYTHONPATH=tests/coverage/compatibility python3 -B -c 'import ndk_guest_checks, ndk_shm; ndk_guest_checks.verify(ndk_shm)'`.
`python3 -B src/compiler/frontends/c99/tests/sdk/shm_views.py` also checks reads and writes in a
second C unit, page alignment, deferred destruction, zero-length writes
and delivery of `SIGSEGV` on an attempted write to a read-only view.
These extra runtime checks do not add coverage entries.

Both x86 targets passed the checks for `shmget`, `shmat` and `shmdt`.
They cover size and permission checks, zero fill, detach and reattachment,
simultaneous writable and read-only views, record assignments, strings and
cross-page memory operations. The x86-64 reference passed all 11 `shmctl`
checks, including key reuse before the final detach. Only the invalid-command
check passed on i686. On this host the pinned i686 wrapper returns `EINVAL`
for `IPC_64 | IPC_STAT` and `IPC_64 | IPC_RMID`. The report retains the full
i686 diagnostic and leaves that control unverified. ARMv7 was linked only.

A ZX C image owns its IPC namespace. Distinct attachment addresses resolve
to one segment at each memory access. The tests cover sharing within that
image. They do not establish sharing between processes, fixed-address
mappings, executable or huge pages, or Android OS access to System V IPC.

## Signal senders

`--senders` checks 37 results for `kill`, `tgkill`, `pthread_kill`, `sigqueue`
and `pthread_sigqueue`. The target is always the current process or thread.
Checks cover signal zero, invalid numbers, error conventions, unblocked
handlers, ignoring pending signals, delivery codes, standard signal
coalescing and real-time payload order across wait calls and signal file
descriptors. Each case restores the prior mask and dispositions. The `--sigdelivery`
program covers 30 checks for four exports. The other seven belong to
`--processkill`. The Moto disagreed on real-time `kill` delivery across two
consumers, so `kill` remains unverified on ARMv7.

## File nodes and metadata

`--nodes` exercises 50 postconditions for `mkfifo`, `mkfifoat`, `mknod` and
`mknodat`. Checks include relative creation after a directory rename,
permissions, `DT_FIFO`, read and write endpoints, duplicate handles,
reopening, hangup delivery and replacing the name of a live pipe. They use
regular files and named pipes, with no device nodes or cross-image traffic.

`--notify` checks 45 postconditions across the four inotify entry points.
Watch identity, replacement, removal, one-shot delivery, short reads,
padding, coalescing, move cookies, duplicate descriptors and unlinked file
lifetimes are checked with private files. No polling sleeps are required.

`--metadata` exercises 53 postconditions for `statx`, `chown`, `lchown`,
`fchown` and `fchownat` with the caller's mapped IDs. It checks retained
handles, nanosecond times, dangling links, set-ID bit changes, mask and flag
validation, and output preservation on failure. No ownership transfer to a
different user or group is claimed.

On the API 28 Moto the node probe exited at its channel removal check.
The metadata probe failed ownership checks involving `statx` and other
`statx` checks. The inotify probe disagreed on `IN_MASK_CREATE` for an
existing watch. The `--watchadd` program keeps all 28 registration checks
together. The `--watchqueues` program covers the 17 remaining checks. The
node, metadata and watch registration exports remain unverified on ARMv7.

## Session and foreground group references

`python3 -B tests/coverage/compatibility/ndk_sessions.py` checks `setsid`,
`setpgid`, `setpgrp`, `killpg`, `forkpty`, `login_tty` and `tcsetpgrp` in a
private PID namespace. The group signal must reach both child members and
leave their parent untouched. Fresh terminals exercise foreground transfer,
restoration, window dimensions and all three standard descriptors, including
an embedded NUL. No case opens the launching terminal. Both x86 references
passed all 15 checks. ARMv7 was linked only. ZX lacks `sys/wait.h`, so
these results remain outside timed coverage.

## Local interfaces and private terminals

`--interfaces` checks 10 exports in 41 cases with no network traffic. It
checks loopback indices, names, list ownership, addresses and masks as well
as Android's empty network and protocol databases. The `--ifrelease` program checks list deallocation separately.
Void cursor controls receive no separate credit.

`--ttypairs` and `--ttycontrols` partition all 57 checks for 17 exports by
export. Both use private pseudoterminals. On the Moto, nine checks differed
from the x86 references. The shell received `EACCES` on slave-side controls,
including `TCSAFLUSH`, flow control, drain and break. The seven affected
exports remain untested on ARMv7, including their successful cases. All 24
checks for those exports run on each x86 ABI. The other 33 checks run on
all three ABIs. No probe opens the launching terminal.

## Aligned storage, system queries and DNS output

Run each standalone check with `python3 tests/coverage/compatibility/ndk_NAME_reference.py`.
Use `alignment`, `machine` or `printq` for `NAME`. Each checks the pinned x86
libraries and verifies the ARMv7 link. For nine timed samples run
`python3 tests/benchmarks/coverage/android_ndk.py --NAME --report website/site/assets/android-ndk-NAME.json`.
Coordinate Moto access before adding `--moto` or recording a separate ARM run.

The 150 allocation checks exercise `aligned_alloc`, `posix_memalign` and
`memalign` with zero, valid and invalid sizes, guards, resizing, writes and
release. The 49 DNS checks compare complete stream and standard output bytes,
packet preservation and error state, including single EDNS options. A separate
multi-option case repeatedly printed the same option on Bionic and was stopped.
ZX advances through the options. This case earns no credit.

The 313 system checks cover 32 exports. The 150 named `sysconf` selectors and
five invalid numbers all belong to one export. Tests compare ABI-specific
limits, live kernel quantities and write boundaries. The first successful
CPU discovery can change `errno` on Bionic. Check both return values and the
second call's `errno`. Cache discovery separately checks the first and
repeated calls. The Moto lacks the CPU cache directory, so the first lookup
returns zero and sets `ENOENT`. Subsequent lookups preserve `errno`.
Thread name changes are restored in the same process.
Cleanup checks exercise paired pushes and pops, including a nested handler.
No thread creation, thread exit or scheduling policy changes are tested.

Thirty-eight checks exercise five POSIX timer exports with `SIGEV_NONE`.
They cover five clocks, independent timers, replacement, invalid times and
expired absolute deadlines. Host timer behavior is kernel-specific. On the
Linux reference host, disarming a `SIGEV_NONE` wall timer cleared its interval
but still reported time remaining. This observation earns no extra credit.
These checks do not cover signals or thread notifications.

## DNS resource record presentation

`python3 tests/coverage/compatibility/ndk_rrtext_reference.py` runs 202 checks
on both pinned x86 Bionic archives and verifies the ARMv7 link. Use
`npm run coverage:android-ndk -- --rrtext` for the executor comparison and
`python3 tests/benchmarks/coverage/android_ndk.py --rrtext --report website/site/assets/android-ndk-rrtext.json`
for the nine timed samples. Coordinate Moto use before adding `--moto`.

Both `ns_sprintrr` and `ns_sprintrrf` format the same answer from a local
packet. Checks cover owner suppression, relative and compressed names,
TTL and class labels, quoted strings, address and mail records, service
locations, type bitmaps, encoded data and dumps for malformed and unknown
records. Every IPv4 buffer size from 0 through 31 checks the result, errno
and the write boundary. A short address field can return the length of the
prefix with `ENOSPC`. No query is sent and no signature is verified.

Separate exploratory runs matched return values and output bytes on 286
records. Bionic sometimes changed errno on the first successful LOC or SIG
format in a process, including an ABI difference for LOC. ZX does not
reproduce those initialization side effects. These runs give no credit.

## Offline DNS questions

`python3 tests/coverage/compatibility/ndk_questions_reference.py` runs 58
checks of three resolver exports on each pinned x86 Bionic archive. It links
ARMv7 only and awards no coverage credit. No packets leave the process.

The checks compare standard, inverse and notify messages byte for byte after
the transaction ID, then check ID changes separately. They cover compressed
labels, class and type, question order and truncation in either argument.
Bionic's `__res_queriesmatch` reports a parse error in the first argument
but can return a match for an incomplete second argument. Validate both
messages independently before comparing them.

Run `npm run coverage:android-ndk -- --hostnames` for numeric `hostent`
records, network bytes, alias lists and caller-owned buffers. No name server
is involved. Use `--pathlimits` for all 20 path selectors, invalid selectors,
file and pipe descriptors, symlinks and terminal name errors. These checks
do not exercise an attached terminal. Time each program separately with
`python3 tests/benchmarks/coverage/android_ndk.py --hostnames --report website/site/assets/android-ndk-hostnames.json`
or `python3 tests/benchmarks/coverage/android_ndk.py --pathlimits --report website/site/assets/android-ndk-pathlimits.json`.
Coordinate Moto use before adding `--moto`.

Compare offline LOC records with `npm run coverage:android-ndk -- --loc`.
The checks compare wire bytes, formatted coordinates, fractional altitude,
precision, invalid axes, unknown versions and truncated output. Time them with
`python3 tests/benchmarks/coverage/android_ndk.py --loc --report website/site/assets/android-ndk-loc.json`.
Coordinate Moto use before adding `--moto`.

Run `npm run coverage:android-ndk -- --questions` for the shared checks and
`python3 tests/benchmarks/coverage/android_ndk.py --questions --report website/site/assets/android-ndk-questions.json`
for timing. Coordinate Moto use before adding `--moto`.

## Resource configuration

`python3 -B tests/coverage/compatibility/ndk_qualifiers_reference.py` checks
107 postconditions for 43 `AConfiguration` exports on ZX, portable and native.
It also tests screen roundness and grammatical gender in an expanded set of
117 local checks. The pinned NDK header defines the constants and signatures.
The C99 guest header implements the public [qualifier field operations](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/native/android/configuration.cpp)
and [change flags](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/libs/androidfw/ResourceTypes.cpp)
using image-local storage. No Android framework objects or C++ binary layouts
are shared. Cases cover field widths, independent writes, two-byte locale
buffers, copying, destruction of the source and exact differences in both
directions. Cleanup calls do not earn `AConfiguration_delete` credit.

The default run only links the physical reference. With the shared Moto free,
add `--moto` to run the API 28 set on the phone. This reference uses the
device's `/system/lib/libandroid.so`. The build checks direct ARM call
relocations and dynamic imports. On the device `dladdr` must identify the
system library for every tested function. The API 28 link stub supplies no
results. Neither mode writes a coverage report or benchmark.

The separate `tests/benchmarks/coverage/android_qualifiers.py` runner records
one warmup and nine USB launches with `--record-moto PATH`. It checks the
system library hash before and after timing. `--use-moto PATH` verifies the
saved sample count, generated source, executable, pinned inputs and complete
reference output against untimed ZX and native runs. Add
`--report website/site/assets/android-ndk-qualifiers.json` during a quiet host window
to time both executors and write the paired benchmark. The 43 entries belong
to ARMv7 only. The denominator remains all four ABI inventories.

## Media format metadata

`python3 -B tests/coverage/compatibility/ndk_mediaformat_reference.py` links the
API 28 ARMv7 reference and runs 111 checks on ZX, portable and native. Add
`--moto` when the physical Moto is free to run just the Android reference.
The checks cover 18 functions and 66 key data exports. Each key has an exact
literal comparison and a two-way lookup using a separately spelled name.
`AMEDIAFORMAT_KEY_TITLE` is absent on the phone. Deletion is cleanup only.
Neither receives credit. No codec, extractor or device support is inferred.

The existing audio stream backend consumes Android media formats but provides
no portable implementation. Android's [media format implementation](https://android.googlesource.com/platform/frameworks/av/+/refs/heads/main/media/ndk/NdkMediaFormat.cpp)
uses C++ framework objects. The C99 frontend instead stores typed values,
owned buffers and returned string snapshots within the image. Checks cover
replacement order, exact types, unchanged outputs after failed reads, copied
keys, aliased buffer inputs and the API 28 description syntax.

The reference checks the NDK header and link stub hashes, direct ARM calls,
key slot relocations and dynamic imports. On every launch it checks the
resolved addresses of both functions and key slots against the physical
`/system/lib/libmediandk.so` before using them. Linking alone earns no credit.

Use `python3 -B tests/benchmarks/coverage/android_system.py mediaformat`
with `--record-moto PATH` to record one warmup and nine timed USB launches.
The runner checks the system library hash on both sides of the capture.
`--use-moto PATH` checks the saved device identity, executable, generated
source, inputs and outputs against ZX and native without timing the host.
Add `--report website/site/assets/android-ndk-mediaformat.json` in a quiet host
window to measure nine host rounds and write both files. Only the ARMv7
entries can be measured by this program.

## Diagnosing media checks

Run `python3 -B tests/coverage/compatibility/ndk_media_trace.py extractor`
for a case-by-case trace on ZX. Use `datasource` or `g711` for the callback
and decoder programs. Each command checks the ARMv7 link first. Add `--moto`
only during a reserved phone window to run that trace once on Android instead.
The phone flushes each message immediately. The codec has a 20-second limit
and each of the two WAV clients has a 12-second limit.
A missing end marker identifies the interrupted case. The descriptor trace
shows entry and return for source binding, track selection, size queries and
packet reads. The callback trace shows the offset, request size and actual
byte count for each read. The decoder executes both streams in the first two
cases and reports their saved results in later cases. Its trace distinguishes
a missing buffer from a PCM mismatch and identifies the first differing byte.
Traces include extra output, are untimed and cannot serve as coverage receipts.

## Android WAV extraction

The Moto passed 32 descriptor and 24 callback checks. Repeated source binds
stalled in a single Android 9 process after 17 or 18 checks. The device
reference forks before using media services and runs the two halves in order
in separate processes. The parent checks the child exit status. All cases
must appear exactly once in the original order. The phone timings include
process startup and the wait for the first client.

`python3 -B tests/coverage/compatibility/ndk_extractor_reference.py` checks
calls and imports for 14 ARMv7 `libmediandk.so` exports. The 32 checks use a
file slice containing integer PCM. They check descriptor lifetime, container
and track metadata, selection, packet boundaries, guarded reads, timestamps,
seeking and end of stream. Stereo cases cover 8, 16, 24 and 32-bit input.
The extractor preserves source frame positions using positioned reads and
keeps packed 24-bit PCM intact. It converts 8-bit and 32-bit PCM to signed
16-bit samples. The
playback decoder in `modules/audio/decode.c` resamples to 48 kHz stereo,
which would change the packet boundaries and source timestamps.

Use `extractor` with the system library driver above. The reference pins
both the API 28 library and the NDK headers. Linking alone, cleanup calls
and format accessors earn no coverage here. This probe covers local PCM
WAV files only. It does not exercise compressed audio, video or network I/O.

`python3 -B tests/coverage/compatibility/ndk_datasource_reference.py` checks
ARMv7 linkage for the `datasource` program in the same driver. Its 24 checks
exercise seven API 28 exports with in-memory PCM WAV streams. Each extractor
retains its own callbacks and user data pointer. The caller keeps the data
alive until the extractor closes the stream. The checks observe callback
replacement, unknown lengths, failed reads, seeking and replay across packet
boundaries. The checks distinguish a complete 2 KiB read-ahead from EOF
after a short fill, including a fill one byte short. Extra bytes outside the
RIFF extent support the full fill and must stay outside the final packet.
The checks observe extractor deletion through the close callback.
Deleting the settings handle is cleanup and earns no coverage. Both input
paths use the same WAV parser and retain one packet until advance or seek.

## Android G.711 decoding

The Moto passed all 44 checks. A recycled input after flush exposed the
previous seven-byte offset again on Android 9. The test queues reusable
buffers at offset zero and checks nonzero offsets on the final input before
end of stream or stop. It does not claim offset reuse across flush.

`python3 -B tests/coverage/compatibility/ndk_g711_reference.py` checks ARMv7
linkage. The `g711` system program uses the synchronous API 28 byte-buffer
interface. It exercises A-law mono and mu-law stereo without audio playback.
For each encoding it decodes all 256 octets and checks the resulting signed
16-bit PCM. The reference tables are pinned to independent FFmpeg output
for bytes 0 through 255 in ascending order, using `-f alaw` or `-f mulaw`,
`-ar 8000 -ac 1` and `-f s16le` output. No host decoder runs in the probe.

The 44 checks on 18 exports include opening the component by its returned
name, timestamp and offset handling, empty waits, output reuse, flushing,
end of stream, reconfiguration and action codes. The WAV extractor keeps G.711 codewords intact and
reports the encoded track MIME type. The decoder uses bounded queues and
preserves interleaved samples at the source rate.
The Android playback backend in `modules/audio/stream-android.c` consumes
system codecs and contains no G.711 decoder. This probe gives no credit for
cleanup, asynchronous operation, other codecs or hardware output.

## Android Looper

`python3 -B tests/coverage/compatibility/ndk_looper_reference.py` verifies the
ARMv7 branch relocations and dynamic imports for seven `libandroid.so` exports.
Linking earns no coverage. The 24 checks use nonblocking pipes to exercise
thread binding, wake coalescing, readiness, hangup, descriptor replacement,
callback removal and re-registration, and the legacy `ALooper_pollAll` export.
They do not establish cross-thread behavior or reference lifetime.

When the Moto is available, `python3 -B tests/benchmarks/coverage/android_system.py
looper --record-moto PATH` checks the system library and records nine runs.
The device program verifies each function address against the system library.
Use `looper --use-moto PATH` with the same driver for an untimed comparison.
Only matching device and guest runs with complete timings qualify for the report.

## Android resource selection

`python3 -B tests/coverage/compatibility/ndk_configmatch_reference.py` links
`AConfiguration_match` and `AConfiguration_isBetterThan` on ARMv7. The 64
filter checks cover exact qualifiers, dimension and SDK thresholds, locale,
keyboard compatibility and density. The 68 ranking checks compare both
argument orders, including ties, packed Filipino and Tagalog codes, implicit
normal screen size and requests with no configuration. Density comparisons
exercise both sides of the [API 28 scaling threshold](https://android.googlesource.com/platform/frameworks/base/+/android-9.0.0_r1/libs/androidfw/ResourceTypes.cpp). The
[Android adapter](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/native/android/configuration.cpp)
calls the first argument's comparison method. The physical run tests that
ordering and [resource selection](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/libs/androidfw/ResourceTypes.cpp).

Use `configmatch` with the system library driver described above. Allocation,
field setup and cleanup receive no additional credit. The r28c header declares
`AConfiguration_setScreenRound`, but the ARMv7 API 28 and 35 link stubs do
not export it. The probe leaves the round-screen qualifier unset.

## Android expansion files

`python3 -B tests/coverage/compatibility/ndk_obb_reference.py` checks ARMv7
linkage for the scanner and three metadata getters. The 29 checks write
[Android OBB footers](https://android.googlesource.com/platform/frameworks/base/+/refs/heads/main/libs/androidfw/ObbFile.cpp)
to closed files and read the metadata after unlink. They exercise the minimum
file size, the 32 KiB footer limit, invalid lengths and markers, independent
scans, package names, signed versions and flag bits. The program calls
`AObbInfo_delete` for cleanup without counting it as a tested export.

Use `obb` with the system library driver described above for the physical
reference and comparison. Only paired, timed results qualify for coverage.

## Android shared memory

`python3 -B tests/coverage/compatibility/ndk_sharedmem_reference.py` checks
ARMv7 linkage for three [shared memory functions](https://developer.android.com/ndk/reference/group/memory).
The 20 checks cover zero fill, distinct simultaneous views of the same bytes,
independence of equal names, exact lengths, duplicate descriptors and mapping
lifetime. Bulk writes cross a page boundary into an offset view. On the API 28
Moto, private views start zeroed even at a page offset. Writes to shared and
private views stay independent. Removing write permission must block new writers
through either descriptor and prevent `mprotect` from upgrading new views while
preserving an existing writable mapping. JNI transfer and
cross-process sharing remain outside the probe.

Use `sharedmem` with the same system library driver as `looper`. A successful
link or an unpaired device run contributes no entries to the coverage totals.

## OpenSL ES and OpenMAX AL engine discovery

`python3 -B tests/coverage/compatibility/ndk_engine_reference.py` builds the
API 28 reference and checks discovery on ZX, native and portable. Add `--moto`
when the phone is available to run only the physical reference. Each data
export is dereferenced through its own slot. The checks compare the named
UUID fields, six node bytes and complete 16-byte representation. The two
query pairs must agree on the count, order, returned identifiers, repeated
lookups and errors for null outputs and invalid indices. Engine creation,
playback and recording remain outside this probe.

Android's [shared engine](https://developer.android.com/ndk/guides/audio/opensl/opensl-for-android)
uses [C++ framework internals](https://android.googlesource.com/platform/frameworks/wilhelm/+/master/src/Android.bp).
The existing stream provider does not implement either discovery API. The
C99 implementation shares identifier storage and a single ordered list in
the image. Public layouts and signatures follow the Khronos headers in r28c.
The interface values and order come from the Moto. The physical executable
checks the library of every function and exported slot, plus the shared
`libwilhelm.so` backing the identifiers. Direct branch relocations and dynamic
imports are checked separately from those address checks.

`python3 -B tests/benchmarks/coverage/android_engine.py --record-moto PATH`
checks all three system library hashes around one warmup and nine timed USB
launches. `--use-moto PATH` compares that receipt with the two untimed host
executors. Add `--report website/site/assets/android-ndk-engine.json` during the host
measurement window to time both and write paired results for ARMv7 only.
