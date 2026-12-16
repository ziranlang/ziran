# Correctness checks for previously unpaired inputs

The original `compression/lz4-compress-text` run returned 561,825,290 instead
of 11,300,133. A fresh package from the frozen compiler and SDK used for the
[65-input comparison](cleverwasm-wide.md) returned the expected value on all
eight calls in one process. Its execution counters recorded 2,374,606 compiled
entries across 27 entered bodies and zero interpreted entries.

The [evidence](cleverwasm-unpaired.json) records the source, Wasm, compiler,
runner, image, native library and execution-counter digests. The package uses
ZX04 and the same frozen runner. The existing harness checks three warmups
and five subsequent calls against the expected i32 before accepting the
execution profile. No benchmark-specific source change was made for this
reproduction.

This is a correctness result. It has no new paired performance measurement
and does not change the published 65 paired or 97 unpaired timing rows. The
other previously unpaired inputs remain outside this checkpoint. The two
interrupted builds retain their unknown outcomes.
