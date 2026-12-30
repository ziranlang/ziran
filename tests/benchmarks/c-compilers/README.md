# C compilers

`compare.py` compares Ziran's C compiler (`ziran cc`) with FTLC, Clang, GCC and TCC. All five
always take part, at `-O2` (TCC has no levels).

    python3 tests/benchmarks/c-compilers/compare.py -o tests/benchmarks/c-compilers/results.json

- **build**: how long each one takes to build `ziran-compile`, with four threads or processes.
- **compiler**: how fast the `ziran-compile` that each one built then builds three examples.
- **programs**: how fast the eight programs in `programs.c` run.

The compilers take turns, and every result is compared: a wrong checksum or a different image
stops the run. Processor time counts, because other work on the computer disturbs it least.
Install the newest [FTLC](https://github.com/rysana-os/ftlc/releases) first. The script writes
`results.json`; do not edit that file by hand. Large pages can favour Ziran's `ziran-compile`
(`src/compiler/driver/memory.c`), and only when the kernel has them free.
