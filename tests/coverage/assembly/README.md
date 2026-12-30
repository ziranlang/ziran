# x86 instruction coverage

## Per-form ZX execution

The execution denominator is every x86-64 instruction form in iced-x86 1.21.0.
Run on Linux x86-64 from the SDK root with `cc`, GNU `as` and `uv`. Running
all GNU references requires MMX, SSE2, SSSE3, SSE4.1/4.2, AVX2, FMA,
AVX-512F/BW/DQ/VL/CD/VBMI/VBMI2/BITALG/VPOPCNTDQ,
BMI1/2, ADX, POPCNT, ABM and LAHF/SAHF in long mode.
`--check-saved` assembles and decodes the examples without executing SIMD code.

```sh
uv run --no-project --with iced-x86==1.21.0 --with pyelftools==0.32 python -B tests/coverage/assembly/forms.py --require-complete
```

`--require-complete` fails if any form lacks execution evidence. Without it,
failures still exit nonzero, and untested forms stay in the report. Use
`--publish` to write the measured report and catalog. Use `--check-saved` to
recheck the inventory, rebuild the lowering checks, regenerate the programs,
assemble and decode the targets again, and audit the saved observations. Omit
`--check-saved` to run GNU, ZX and native executables again.

Every form has a frontend check in each syntax. `forms.py` builds the current
`ziran_asm_lower_x86_64` API and feeds it the exact source from the verified
encoding inventory in a `main` wrapper. Some samples require addressing modes
or branch targets outside the portable subset. These are diagnostics for those
operands only. Never execute the general encoding corpus. It includes privileged
operations, arbitrary memory references and uncontrolled jumps.

`scalar.py` generates controlled inputs and expected output bytes independently
of the implementation. Up to twelve tests share one program. Each marked target
has a separate output position. GNU local symbols delimit the instruction, and
iced must decode exactly one instruction between those labels. Both dialects
must give the same opcode ID and bytes. Setup, observation, padding and helper
instructions receive no credit. The tests cover selected data results, carry,
sign, condition outcomes, short and near branches, stack and local control flow.
At arithmetic boundaries, a separate observation packs CF, OF, ZF, SF and PF
into bits 0 through 4 before any flag-changing operations. The expected byte
comes from integer arithmetic at the selected width and even parity of the low
byte. Signed multiply checks only its defined carry and overflow flags. Shift
counts that mask to zero check preservation of the operand and incoming carry.
These tests do not assert equivalence of all registers, flags or possible operands.

The GNU `{load}` selector tests the opposite ModRM direction for register pairs.
Immediate stores use an allocated stack slot, and `rex.W nop` selects the 64-bit
no-op. The encoding suite's `--check-current` also compares GNU and Ziran
object bytes for the register direction selectors and `rex.W nop`, including
ADC and SBB. Carry and borrow tests set CF with CMP. They check both values
of the incoming carry at signed and unsigned boundaries and verify that CLC,
STC and CMC preserve the other observed flags. Rotates use a width-sized ring
with an extra carry bit for RCL and RCR. They check masked counts, full turns
and single-step overflow. Bit tests include indices beyond the operand width.
Zero-input bit scans check ZF without reading the undefined result. Other probes check
bit scans and updates, double shifts, byte swaps, exchange, the high product
half, and a sum of quotient and remainder. Division uses small double-width
dividends and a fixed nonzero divisor. Probes for unsupported groups build
separately so a rejection only affects that form.

For a separate count sweep run `python3 -B tests/coverage/assembly/rotate_counts.py`.
For each rotate and width the test fixes one input pattern, varies CL from 0
through 255 with both carry inputs and compares all eight bytes of RAX and CF
against an independent ring model, GNU, saved ZX and native export. This adds
no forms to the site denominator. An SDK rebuild error aborts measurement.

The extended scalar tests compare the full register for sign extension,
bit counting, extraction and deposit, variable shifts and carry chains. They
include zero inputs for leading and trailing zero counts, counts beyond the
operand width for BMI2 shifts, and distinct incoming CF and OF for ADCX and
ADOX. MULX checks both halves of the product. The LAHF and SAHF tests observe
flag transfer directly.

`packed.py` computes each integer lane in Python, with signed conversion, wrap,
saturation or rounding as required by the operation. The GNU program loads two
registers from temporary stack slots. It stores the result and combines all
64-bit differences with OR. Only an exact match returns 1. The same source is
used for ZX. The programs restore the stack and clear MMX state before calling
`putchar`. VEX and EVEX forms are decoded separately, including the unmasked
128- and 256-bit EVEX forms selected with `{evex}`.

`lanes.py` checks shifts, rotates, permutations, sign and zero extension and
lane selection across 128-bit boundaries. `packs.py` covers narrowing,
saturation, horizontal operations, double shifts and paired products.
`masks.py` reads the entire mask through a general register. `transfers.py`
uses separate load and store targets, including dynamically aligned stack
slots, masked compression, expansion, blending and packed conversions.
A separate GNU control replaces each vector target with `nop` in both syntaxes.
Every observation must change for measurement to proceed.
Transfer tests clear the destination register before a load and overwrite the
stack slot with zeros before a store. Every expected transfer byte is nonzero.

`floats.py` compares binary32 and binary64 results bit for bit using finite
inputs with exactly representable results. It checks operand order, alternating
signs and untouched scalar lanes. It does not establish correct behavior for
all rounding modes, exception flags, NaNs, subnormals or cancellation in FMA.
The conversion tests include fractions to distinguish rounding from truncation.

If the ZX build rejects the marked target, the report includes the assembler
diagnostic when available and the form fails. When the diagnostic identifies a
setup line before the target, the form remains untested. Neither case supplies
backend output. `--check-saved` exits nonzero when it confirms failures.

The GNU executable must match the expected bytes before we compare the saved
ZX and native runs. A missing byte, unexpected length, failed stage or wrong
status cannot pass. The catalog counts one form once across all vectors and
both syntaxes. A source accepted by the frontend with no controlled test stays
untested. The separate example score below is a program regression suite.

## Example programs through ZX

From the SDK root on Linux x86-64 with GNU `as` and `cc`, run

```sh
python3 -B tests/coverage/assembly/execution.py
```

Each row of `probes.json` contains an ID, group, description, expected exit
status, AT&T body and Intel body. Console cases also specify ASCII `stdin` and
`stdout`. Both streams default to empty. The harness adds the syntax directive for
Intel, a global `main` in `.text` and a final `ret`. Each dialect goes through
these steps in a fresh temporary directory.

```sh
as --64 input.s -o main.o
cc -Wl,-z,noexecstack main.o -o reference
./reference
./ziran build input.s --target zx -o image.zx
./ziran run image.zx
./ziran build image.zx --target native -o native
./native
```

The GNU executable must produce the pinned exit status and output. The harness
removes the source after building the image, then checks that execution and
native export leave the saved image unchanged. Both dialects must match GNU on
both runs with identical input, byte-for-byte stdout, empty stderr and the same
low eight bits of `main`. A failed build, timeout or mismatch fails the routine.
An invalid reference aborts measurement.

The programs sample register widths, arithmetic, bit operations, condition
flags, branches, stack operations, local calls and console I/O. They do not
establish instruction-wide coverage, equivalence of machine state or results
on other backends.

Use `--publish` to regenerate the Assembly reports and catalog, including
observed failures. `--check-saved` audits the saved sources, statuses and
per-dialect results against the current probes without running the compiler.
Both modes exit nonzero for incomplete results.

## Instruction encoding

Run from the SDK root with `uv` and a C99 compiler.

```sh
uv run --no-project --with iced-x86==1.21.0 --with pyelftools==0.32 python -B tests/coverage/assembly/run.py --require-complete
```

Use `--check-current` to reassemble all saved sources offline and compare the
current objects and saved objects with the independent references. Use
`--check-saved` to audit just the saved evidence without changing the reports.
With the dependencies cached, add `--offline` after `uv run`. This verifies
all three instruction inventories against iced, checks that both syntaxes used
the same reference sample, and decodes the saved output or compares it with
fresh independent encoder bytes. Run `--require-complete` to test the current
assembler itself.

`--inventory-only` counts all real instruction forms per mode without running the assembler. `--require-complete` returns failure if any form fails or lacks evidence. Each case assembles a single source instruction in a fresh process. Use `.code16` and `.code32` for the corresponding instruction modes within the ELF64 container. Rejection of a mode directive is a failed build for the dependent case. This is independent of the ability to emit 32-bit ELF files. An error or changed decoded instruction fails the case. Malformed objects, compiler crashes, timeouts and changed upstream vectors stop the measurement. Multiple valid encodings can express the same operation. The comparison requires the specific opcode form and operands.

The inventory uses `OpCodeInfo` and test vectors from [iced 1.21.0](https://github.com/icedland/iced/tree/v1.21.0/src/UnitTests/Intel) (MIT, copyright 2018–present iced project and contributors). The pinned decoder supplies input examples and independently reads the ELF text with the same processor options (including KNC, AMD and MPX). Cases that disable invalid-encoding checks are excluded. Within the preferred decoder mode, a memory operand takes priority so that otherwise ambiguous register-to-register instructions distinguish the two ModRM directions. Ties use the shortest vector. EVEX and MVEX cases request `{evex}` or `{mvex}` to distinguish overlapping spellings. MVEX comparisons spell out their immediate predicate. The distinct KNC operations that iced formats as `undoc` use `vundoc_` followed by the lowercase opcode suffix after `_512_` in the iced Code identifier. Duplicate x87 register opcodes use dotted selectors, Intel environment and state transfers use explicit size suffixes, and Cyrix PMULHRW uses the `pmulhrwc` spelling. The encoder supplies exact byte references for the remaining forms, including x87 mnemonics that decode as WAIT and a second instruction, early POP CS, and the MONTMUL address widths without decoder vectors. No instruction is executed. Newer ISA extensions and combinations of prefixes and operands beyond those samples are outside this measurement.

The inventory contains 4,690 forms in 64-bit mode and 4,169 each in 16- and 32-bit modes. All 13,028 mode-specific forms require both dialects to pass. When a formatter loses information, the source requests the exact variant using the assembler's operand-size, direction, alternate-opcode or instruction-set selectors. For example, `vprefetch0.knc` selects VEX and `{mvex} vprefetch0` selects MVEX. The decoder comparison still includes the original opcode ID, operands and processor options. The case details show the source, reference bytes and emitted bytes individually.

## EVEX rounding and exception suppression

Run the additional register-operand checks offline with the cached dependencies.

```sh
uv run --offline --no-project --with iced-x86==1.21.0 --with pyelftools==0.32 python -B tests/coverage/assembly/run.py --check-decorators
```

The 64-bit check compares emitted bytes with the iced encoder for all four
rounding modes on 188 forms and suppression of exceptions alone on 100 forms.
Each instruction uses low registers and a second set of high registers, with
mask register `k7` and zeroing where allowed. The two syntaxes must match on
all 3,408 comparisons. Four conversions from 32-bit
integers to double precision are exact. The encoder metadata lists rounding
for them, but the formatter omits it. The check requires the assembler to reject
the 32 explicit rounding requests for these conversions. This test leaves the
saved instruction counts and reports unchanged.
