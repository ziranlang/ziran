#!/bin/sh
# zxv_string decoding of C strings built at run time: UTF-8 forms, malformed
# bytes, a surrogate pair across a chunk boundary and one megabyte of text,
# which must decode in linear time.
set -eu
cd "$(dirname "$0")/../.."

work=$(mktemp -d /tmp/ziran-zxv.XXXXXX)
trap 'rm -rf "$work"' EXIT

make -s build/ziran-compile build/ziran-run
./build/ziran-compile build tests/zxv/decode.c -o "$work/decode.zx"
timeout 60 ./build/ziran-run "$work/decode.zx"

./build/ziran-compile build tests/zxv/binary.ts -o "$work/binary.zx"
timeout 60 ./ziran run "$work/binary.zx"
./build/ziran-compile build tests/zxv/binary-call.lua -o "$work/binary-call.zx"
timeout 60 ./ziran run "$work/binary-call.zx"
