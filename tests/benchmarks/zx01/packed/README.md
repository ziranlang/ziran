# Packed ZX01 instructions in C

This folder holds a C99 encoder and bounded decoder for the
[short header](../README.md#storage-assumptions) that `storage.py` models. A
reserved escape keeps every ordinary ZX01 instruction lossless. The code exists
only to measure sizes and decoding. No compiler, reader or runtime accepts the
packed form as ZX01, and nothing here writes a `.zx` file.

## Results

[`results.json`](results.json) records the measurement. Decoding was timed on an
Intel Core i7-8700 with gcc 15.2 at `-O2`. The machine used the `powersave`
governor of `intel_pstate` with turbo enabled. The run used one thread and held
the benchmark lock exclusively. Other processes kept the one-minute load
average between 3.2 and 3.5. The run made 51 rounds after two warm-up rounds.
Each value is the median number of nanoseconds per instruction, with the 25th
and 75th percentiles in brackets.

| Input | Instructions | Walk | Load | Packed | Packed ÷ load |
| --- | ---: | ---: | ---: | ---: | ---: |
| Library | 1 | 5.56 [5.51–5.67] | 8.04 [7.95–8.16] | 10.11 [10.00–10.27] | 1.26 |
| Hello | 60 | 1.80 [1.80–1.84] | 2.57 [2.56–2.62] | 5.33 [5.31–5.41] | 2.07 |
| Guest | 79 | 1.64 [1.62–1.68] | 2.77 [2.68–2.83] | 5.52 [5.49–5.61] | 1.99 |
| Explorer | 58,512 | 2.22 [2.19–2.25] | 6.39 [6.34–6.50] | 9.93 [9.88–10.05] | 1.55 |
| Kanban | 264,030 | 2.15 [2.12–2.19] | 4.85 [4.78–4.93] | 8.90 [8.86–8.97] | 1.83 |
| Terminal | 152,260 | 2.15 [2.13–2.17] | 5.39 [5.32–5.46] | 9.59 [9.55–9.69] | 1.78 |
| Workbook | 88,865 | 2.29 [2.28–2.30] | 6.55 [6.47–6.63] | 10.09 [10.05–10.23] | 1.54 |
| Library, Hello and Guest | 140 | 1.75 [1.73–1.77] | 2.72 [2.68–2.78] | 5.48 [5.45–5.55] | 2.01 |
| Four applications | 563,667 | 2.19 [2.16–2.20] | 5.43 [5.38–5.47] | 9.40 [9.37–9.46] | 1.73 |

- **Walk** checks every ordinary header, extended count and operand span in
  place. It copies nothing.
- **Load** performs the same checks and copies every word into a host-order
  buffer.
- **Packed** decodes the compact bytes into the same buffer. It also rejects
  noncanonical input. Its words match those from the load in every pass.

At these medians the four applications take 5.3 ms to decode packed, 3.1 ms
to load and 1.2 ms to walk. The one-instruction library mostly measures the
cost of each call. An earlier run of the same codec gave application medians
within 0.5% of these.

The byte counts match `storage.py` exactly. The C encoder produces the same
bytes as its short-header stream for all seven images.

| Whole images, in bytes | Current | Packed | Reduction | Current gzip | Packed gzip | Reduction |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four applications | 9,571,628 | 5,809,428 | 39.31% | 2,308,984 | 2,093,450 | 9.33% |
| Library, Hello and Guest | 3,332 | 2,432 | 27.01% | 1,206 | 1,178 | 2.32% |
| All seven | 9,574,960 | 5,811,860 | 39.30% | 2,310,190 | 2,094,628 | 9.33% |

Instruction records in the four applications shrink by 55.23%, from 7,180,824
to 3,215,111 bytes. That is 12.74 bytes per instruction before and 5.70
after. Block padding adds 177,485 bytes, and the 6,507 function length words
add 26,028. Compression uses gzip level 9 with zlib 1.3.1 and a zero
timestamp.

`add.i32 v0, v1` packs to exactly `0c 82 00 01`, four bytes instead of
twelve, and the self-test asserts it. The applications contain 57,171
`add.i32` instructions. 11,239 take four bytes. The other 45,932 take six
because an operand is 256 or more. None needs ten. These counts equal the
census in [zx01-instruction-size.json](../../suites/zx01-instruction-size.json).

### Differences from the storage model

None of the seven inputs has an opcode of 128 or more or a type of 32 or more.
None uses an extended count either. The escape is therefore never used, and
every total equals the `short_header` column in both snapshots. Where
`storage.py` rejects an instruction, the escape stores it with two more bytes
than the short header, before block padding.

## Method

[packed.h](packed.h) documents the format field by field.

- The short header packs a 7-bit opcode, 5-bit type, 2-bit width code and
  2-bit count code into two bytes. Counts of 3 or more follow as a minimal
  LEB128 value of at most 32 bits. All operands share the width of 1, 2 or 4
  bytes that fits the largest one.
- Width code 3 is the escape. Its low two bits carry the real width and are
  followed by a full opcode byte and a full type byte.
- Ordinary extended counts of 65,535 or more and 32-bit operands round-trip.
- The decoder accepts only the bytes the encoder would produce, so decoding
  and re-encoding reproduces the input. It reports a named status and the
  exact bytes consumed. It never reads past the given length or writes past
  the given capacity.

`bench selftest` runs the following checks:

- 879 boundary cases. Counts run from 0 to 2,097,152 across the extended
  count and every change of LEB128 length up to four bytes. Operands sit at
  every width change. Opcode/type pairs cover both short and escaped headers.
- Every truncation point of every packed and ordinary boundary case must fail
  as truncation and report zero bytes consumed.
- 30 malformed inputs, each expecting one exact named error, and 5 valid
  controls. They include five-byte LEB128 counts, overflow and every escape
  error.
- Fixed-seed fuzzing (seed `0x5a5830315a583031`): 200,000 random
  instructions, 20,000 random blocks with partial-result checks, 400,000
  random word headers and 2,000,000 random or mutated byte strings. The byte
  strings sit at the end of exact allocations. An accepted string must
  re-encode to exactly the bytes consumed.

The self-test performs 915,155,613 checks and reaches every status. It also
passes under AddressSanitizer and UndefinedBehaviorSanitizer with clang.

`packed.py` drives the measurement:

1. It inspects each pinned input with `ziran-compile inspect --details` and
   checks the reported and actual SHA-256 against the census.
2. The C program walks every function record and checks each boundary like
   `storage.py`. It encodes every block and decodes it back to the original
   words. It builds the same whole-image stream as `storage.py` and rebuilds
   the original image byte for byte from that stream.
3. `packed.py` compares that stream with the bytes from `storage.py`, the
   [storage snapshot](../../suites/zx01-storage.json) and the census totals.
4. The timing decodes every block of an image repeatedly until each sample
   covers at least 2,000,000 instructions. It rotates the order of walk, load
   and packed each round and reads `CLOCK_MONOTONIC`. Group values add the
   per-pass times of their members within a round before taking the median.

The recorded results inspected the inputs with an SDK compiler built from
committed revision `eaf525bd1`. A compiler that retires builtin 16 rejects the
pinned `guest.zx`.

```sh
# Sizes, cross-checks and development timing on this checkout
python3 tests/benchmarks/zx01/packed/packed.py --compiler PATH/TO/ziran-compile
# Final timing on another host
python3 tests/benchmarks/zx01/packed/packed.py --compiler PATH --prepare DIR
flock /run/lock/ziran-benchmark.lock python3 DIR/packed.py --measure DIR --runs 51
```

The driver builds with `cc -std=c99 -pedantic-errors -Wall -Wextra -Werror -O2`
in a temporary or given directory, never in the SDK `build/`. `--prepare`
copies the sources and the verified inputs as length-prefixed records into
`inputs.bin`. `--measure` rejects any input or packed stream whose SHA-256
differs from the prepared host.

## Limits

- These figures say nothing about loader, startup, verification, first-frame
  or execution speed. Only the instruction records are decoded, with warm
  caches and repeated passes over images up to 4.5 MB.
- An ordinary ZX01 reader on a little-endian host can use words in place, so
  the walk is the relevant floor. The packed form always needs a decode pass,
  or a reader that executes the compact bytes directly. No such reader was
  measured.
- The numbers come from one machine and one compiler at `-O2`.
- Only the self-test exercises the escape and extended counts, because the
  seven inputs use neither.
- The sizes assume the storage layout of `storage.py`: unchanged pools, a
  four-byte length per function and block payloads padded to four bytes.
