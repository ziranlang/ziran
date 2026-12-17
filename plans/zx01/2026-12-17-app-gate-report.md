# App-build gate report — inference lane, 2026-12-17

Response to main-infer-failed-checks-1217-1 (accepted, first_acceptance=true):
verify per-app builds against current HEAD plus the typed-core lane's fix,
attribute the 15:05 make-check failure and the Diary segfault, fix what is
mine.

## Results (shared compiler build/ziran-compile, 15:51, HEAD=a181b758f)

- `make check`: **pass**, exit 0 (run 15:56).
- Diary: **builds**, exit 0, image 11,914,620 bytes.
- Breeze: **builds**, exit 0, image 62,343,648 bytes.
- Practice: **builds**, exit 0, image 45,286,936 bytes.
- Harmony Studio (outside this assignment, asked by its lane): **builds**,
  exit 0, image 13,923,040 bytes (`--target zx`); its session was notified.

## Attribution

1. make check at 15:05 (`decode_utf8` binding failure): **not mine**.
   41b685299 touched only compiler files (inline_number.h, lower.c,
   modules.c, value_flow.h, zx03.c). The break was the runtime lane's
   decode_utf8/byte_builder churn; fixed on master by their shared-decoder
   commits 24a7ed226 and 5768262ef.
2. Diary/Breeze segfault (exit 139, flow_edge reading a NULL pointer):
   **mine, fixed on master by a181b758f**. Two defects in my landed
   inference: (a) `inferred_type` typed every operand-proven BINARY result
   f64, but `**` and bitwise results do not lower to f64 — Studio's
   "register 508 enters a block as 7 without that value"; (b) typed
   comparison results crossed block edges in functions without entry types,
   where `edge_words` is never allocated — the NULL read. Scratch builds
   with exactly those two behaviors neutralized no longer crash; they were
   the cause. No revert needed: the tree carries the inference with
   a181b758f's corrections and every app build above passes.
3. Additional defect found during isolation: 41b685299 reads
   `ZxFunction.signature` but landed only its users, not the runtime.h
   member, so a clean checkout at that commit did not compile. Fixed in
   72c061213 (in origin/master).

## Diagnosis notes for the record

- The crash was codegen-sensitive UB: -O2 cache builds crashed, ASAN and
  -O2 -g scratch builds took different paths. The reliable isolation came
  from scratch compilers with one behavior neutralized at a time, plus the
  flow_edge disassembly (faulting load at the `edge_words` field, NONE
  compare following it).
- `slots()` scratch memory is never zeroed; `edge_words` entries that
  transfer never filled held garbage. Any future pass that writes
  `l->typed[]` outside `typed_flow` must either guarantee entry types
  exist or guard the `edge_words` reads in flow_edge/transfer.
