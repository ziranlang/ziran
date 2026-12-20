#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
out=${1:?pass a scratch directory}
mkdir -p "$out"
./ziran build tests/benchmarks/guest/counter.tsx -o "$out/counter.zx"
./ziran build tests/benchmarks/guest/replacement.tsx -o "$out/replacement.zx"
cc=${GUEST_CC:-clang-19}
if [ -n "${ANDROID_LLVM:-}" ]; then
    case $("$cc" -dumpmachine) in
        armv7*-linux-android*) abi=armeabi-v7a ;;
        aarch64*-linux-android*) abi=arm64-v8a ;;
        *) echo "Unsupported Android guest compiler target" >&2; exit 1 ;;
    esac
    llvm=$ANDROID_LLVM/$abi
    cp "$llvm"/lib/*.so "$out/"
    libs="-L$out -lLLVM"
    log=-llog
else
    llvm=$(llvm-config-19 --prefix)
    libs=-lLLVM-19
    log=
fi
"$cc" -std=gnu11 -O2 -Wall -Wextra -Werror -I"$llvm/include" -Isrc -DZIRAN_GUEST_LLVM \
    -shared -fPIC -fvisibility=hidden src/zx/guest_llvm.c $libs -Wl,--no-undefined -o "$out/libzxguest.so"
core=$(make -s --no-print-directory -f Makefile --eval='guest-core:;@echo $(ZX_CORE)' guest-core)
set -- -std=gnu11 -O2 -g -Wall -Wextra -Isrc -Imodules/host -ffunction-sections -fdata-sections \
    -DZIRAN_GUEST_PROFILE -DZIRAN_GUEST_TEST -DZIRAN_NATIVE -DGUEST_RETIRE_TEST \
    tests/benchmarks/guest/host.c tests/benchmarks/guest/retire.c -Wl,--wrap=zx_guest_open modules/host/services.c \
    modules/embedded-app/embedded.c src/zx/guest.c src/zx/execute.c $core \
    -Wl,--gc-sections -lm -ldl -pthread $log
if [ "${GUEST_SANITIZE:-0}" = 1 ]; then
    # The runtime calls LLVM code with no Clang function type metadata.
    set -- "$@" -O1 -fsanitize=address,undefined -fno-sanitize=function -fno-omit-frame-pointer
fi
"$cc" "$@" -o "$out/portable"
"$cc" "$@" -DZIRAN_GUEST_LLVM -Wl,--wrap=zx_guest_address src/zx/compiled.c src/compiler/codegen/native/llvm.c -o "$out/adaptive"
