# FTLC on Ziran's C tools

[FTLC](https://github.com/rysana-os/ftlc) worked on all four standalone ZX specification tools. The Linux compiler driver failed with FTLC 0.4.25 and builds with 0.4.28 and `src/platform/posix/ftlc.h`. Make builds every tool with `CC` by default. With `make FTLC=1`, or `ZIRAN_FTLC=1` in the environment or in `~/.config/ziran/build.mk`, it builds `build/ziran-compile`, `build/ziran-cache` and the Android dependency helper with FTLC on x86-64 Linux. FTLC needs AVX2 and BMI2; on other CPUs and systems such a build stops with the reason. `make production` builds with Clang. `tools/ftlc.sh` uses 0.4.28 or later from `PATH`, or downloads and verifies 0.4.28. If it can do neither, the build stops with the reason. Native applications, `ziran-run` and shared providers need system libraries and keep the native compiler and linker. `make TCC=1` builds `ziran-run` and the shared providers with TCC instead, through `tools/tcc.sh` and `src/platform/posix/tcc.h`. Set `CC` to choose another compiler.

## Measurements on Omega

Six fresh compile-and-link processes per compiler and input, one logical CPU, compiler order rotated every round. Each output was removed before the next build. No compiler cache was enabled. The OS file cache stayed warm and other jobs ran on the machine. Times include startup and linking. They exclude running the output. RSS is the median peak reported by Linux `wait4`, not a sum across concurrent subprocesses. File sizes include different runtime and linking choices.

| Source | Compiler | Median ms | Peak KiB | Executable bytes | Six wall times in ms |
|---|---|---:|---:|---:|---|
| C99 fixture | GCC | 40.01 | 25,788 | 15,952 | 54.31, 32.66, 41.11, 38.91, 61.23, 38.31 |
| C99 fixture | Clang | 74.37 | 99,982 | 16,048 | 79.91, 56.91, 69.97, 59.14, 78.76, 93.21 |
| C99 fixture | FTLC | 17.64 | 21,146 | 3,264 | 22.62, 12.65, 7.47, 12.57, 30.52, 35.30 |
| ZX checker | GCC | 677.83 | 54,992 | 47,248 | 669.53, 539.37, 578.68, 750.78, 686.12, 703.82 |
| ZX checker | Clang | 1,039.42 | 124,874 | 58,712 | 1085.25, 904.70, 1081.68, 977.03, 1068.81, 1010.02 |
| ZX checker | FTLC | 112.72 | 38,174 | 103,360 | 155.60, 121.47, 103.54, 93.75, 114.55, 110.89 |

Inputs were `src/compiler/frontends/c99/tests/main.c` (compiler `a91bf80`) and `spec/zx-spec/tests/wire-framing.c` (spec `54ffb76`). Each command used `-std=c99 -O2 -Ispec/zx-spec/src SOURCE -o OUTPUT` from the SDK root. FTLC also used `-j 1`. Versions were GCC 14.2.0, Clang 19.1.7 and FTLC 0.4.25 x64-linux, SHA-256 `e25c9f0607bf5edcc5347b7ca9f64c051edff881c563bbd8755e0c52fa835160` from the [release checksums](https://rysana.com/ftlc/releases/0.4.25/checksums.txt).

All fixture runs printed the expected line. Every checker printed the same JSON for Ziran's C fixture and React TSX images and rejected a four-byte `ZX01` file. Both valid image hashes stayed unchanged. Ziran generated these images. The timings measure compilation of the C checker itself.

## Compatibility

Using the strict flags from `spec/zx-spec/Makefile`, FTLC built the checker, SSA oracle, compact reader and metadata tests. The suite passed 2,933 conformance fixtures, 15,349 reachable graphs, 63 program images and 80 canonical images with five comparisons. The specification package already accepts `make -B CC='ftlc -j 1' check` in its own directory. For this trial the equivalent commands used temporary outputs to preserve the shared checkout's binaries.

The standalone cache utility and a syntax check of `src/compiler/driver/main.c` encountered missing declarations for `renameat`, `seekdir`, `telldir` and `mkdirat`. Setting `CC` to FTLC for the native build of the C fixture image failed at `-E -CC` in `tools/compiler-cache.py`. FTLC also rejected a GCC-built ELF object in a separate link test. Removing a flag would leave the [object format restriction](https://github.com/rysana-os/ftlc/blob/master/docs/differences.md) in place. None of these failed builds contributes to the timing table.

## Integration checks on Omega

The FTLC and GCC register fixtures generated identical 75,537-byte LLVM output. That output passed the x86-64 region tests at `-O2` and `-Os`, with and without ThinLTO, and linked through the Android NDK for ARMv7 and AArch64. The macro, scope, profiling and header-reuse tests also passed with FTLC. The C99 frontend reference test retains its system compiler because FTLC rejects `-fno-builtin`.

For the Android host helper, six alternating fresh builds used `-std=c99 -O2 -Wall -Wextra` on `main.c` and `profile.c` in `src/compiler/tools/android_crypto`. FTLC used `-j 1`. GCC took 198.81, 339.10, 149.41, 842.06, 155.61 and 362.62 ms (median 268.96 ms). FTLC took 646.57, 65.44, 55.78, 69.86, 84.45 and 72.33 ms (median 71.10 ms). The shared host had substantial scheduling noise. These timings exclude the dependency build itself. The FTLC-built helper prepared the ARMv7 storage profile with NDK 28.2.13676358 and reused the same completed library on its second invocation.
