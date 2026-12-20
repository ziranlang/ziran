#!/bin/bash
set -euo pipefail
# Run from repository root through desktop_run only after guest integration.
out=${1:?pass a fresh scratch output directory}
cc=${GUEST_CC:-clang-19}
compiler=${ZIRAN_COMPILE:?point to the freshly verified current compiler}
mkdir "$out"
for source in groups groups-other; do
  "$compiler" build "tests/benchmarks/guest/$source.ts" --target zx -o "$out/$source.zx"
done
llvm=$(llvm-config-19 --prefix)
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -I"$llvm/include" -Isrc \
  -DZIRAN_GUEST_LLVM -shared -fPIC -fvisibility=hidden src/zx/guest_llvm.c \
  -lLLVM-19 -Wl,--no-undefined -o "$out/libzxguest.so"
core=$(make -s --no-print-directory -f Makefile --eval='guest-core:;@echo $(ZX_CORE)' guest-core)
# Use the same runtime sources as the real guest benchmark, without its UI host.
"$cc" -std=gnu11 -O2 -g -Wall -Wextra -Isrc -Imodules/host \
  -DZIRAN_GUEST_LLVM -DZIRAN_GUEST_PROFILE -DZIRAN_GUEST_TEST -DZIRAN_NATIVE \
  -ffunction-sections -fdata-sections tests/benchmarks/guest/groups.c \
  src/zx/guest.c src/zx/execute.c src/zx/compiled.c src/compiler/codegen/native/llvm.c $core \
  -Wl,--gc-sections -Wl,--wrap=compiler_llvm_guest \
  -Wl,--wrap=zx_guest_compiled_hit -Wl,--wrap=zx_guest_hit -Wl,--wrap=zx_guest_address \
  -lm -ldl -pthread -o "$out/groups"
