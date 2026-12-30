#!/bin/sh
# zxv_string decoding of C strings built at run time: UTF-8 forms, malformed
# bytes, a surrogate pair across a chunk boundary and one megabyte of text,
# which must decode in linear time.
set -eu
cd "$(dirname "$0")/../.."
repo=$PWD
export ZIRAN_ROOT="$repo"

work=$(mktemp -d -t ziran-zxv.XXXXXX)
trap 'rm -rf "$work"' EXIT

make -s build/ziran-compile build/ziran-run build/zx-core runner-portable
make -s -C spec/zx-spec build/zx01-check
# The lanes below are independent and run at the same time; each writes
# its own log, printed in order. A lane stops at its first failing step.

compiler() {
python3 -B tests/compiler/accessor_signatures.py
python3 -B src/compiler/frontends/c99/tests/sdk/c99_reachability.py
python3 -B tests/compiler/descriptor_merge.py
python3 -B tests/compiler/promise_types.py
}

c_programs() {
./build/ziran-compile build tests/zxv/rounding.c -o "$work/rounding.zx"
timeout 60 ./build/ziran-run "$work/rounding.zx"
./build/ziran-compile build "$work/rounding.zx" --target native -o "$work/rounding"
timeout 60 "$work/rounding"
./build/ziran-compile build tests/zxv/memory_widths.c -o "$work/widths.zx"
timeout 60 ./build/ziran-run "$work/widths.zx"
./build/ziran-compile build "$work/widths.zx" --target native -o "$work/widths"
timeout 60 "$work/widths"
./build/ziran-compile build tests/zxv/callbacks.c -o "$work/callbacks.zx"
./build/ziran-compile build "$work/callbacks.zx" --target native -o "$work/callbacks"
for runner in "./build/ziran-run $work/callbacks.zx" "$work/callbacks"; do
  if $runner >"$work/callbacks.out" 2>"$work/callbacks.txt"; then
    exit 1
  fi
  grep -q 'callbacks ok' "$work/callbacks.out"
  grep -q 'callbacks.c:41: in divide' "$work/callbacks.txt"
  grep -q 'callbacks.c:37: in apply' "$work/callbacks.txt"
  grep -q 'callbacks.c:67: in __c_main' "$work/callbacks.txt"
done
for program in modules/crypto/tests/context.c modules/text/tests/buffers.c; do
  ./build/ziran-compile build "$program" -o "$work/module.zx"
  timeout 60 ./build/ziran-run "$work/module.zx"
done
for header in crypto/digest32 crypto/sha256 crypto/sha256_stream crypto/ziran_crypto \
  text/ziran_text text/encoding bytes/utf8 bytes/unicode; do
  printf '#include <ziran/%s.h>\nint main(void) {\n  return 0;\n}\n' "$header" >"$work/header.c"
  ./build/ziran-compile build "$work/header.c" -o "$work/header.zx"
  ./build/ziran-run "$work/header.zx"
done
./build/ziran-compile build tests/zxv/error_lines.c -o "$work/lines.zx"
./build/ziran-compile build "$work/lines.zx" --target native -o "$work/lines"
for runner in "./build/ziran-run $work/lines.zx" "$work/lines"; do
  if $runner 2>"$work/lines.txt"; then
    exit 1
  fi
  grep -q 'error_lines.c:9: in inner' "$work/lines.txt"
  grep -q 'error_lines.c:15: in outer' "$work/lines.txt"
  grep -q 'error_lines.c:20: in __c_main' "$work/lines.txt"
done
for program in object_state.c object_state.js object_state.py clone.js date_range.js intl.js intl_types.ts \
  parents.js parents_shared.lua parents_none.lua shared_key.js shared_key_symbol.js inherited_list.js new_fields.js; do
  ./build/ziran-compile build "tests/zxv/$program" -o "$work/object-state.zx"
  timeout 60 ./build/ziran-run "$work/object-state.zx" >"$work/object-state.txt"
  if [ -e "tests/zxv/$program.txt" ]; then
    diff "tests/zxv/$program.txt" "$work/object-state.txt"
  fi
done
# A Python program without JavaScript still sees JavaScript's names until step 3
# of the object model plan takes them out of the runner.
./build/ziran-compile build tests/zxv/parents_none.py -o "$work/parents-none.zx"
timeout 60 ./build/ziran-run "$work/parents-none.zx" >"$work/parents-none.txt"
if diff tests/zxv/parents_none.py.txt "$work/parents-none.txt" >/dev/null; then
  echo "parents_none.py passes: run it as a normal test" >&2
  exit 1
fi
grep -q "^constructor True " "$work/parents-none.txt"
echo "KNOWN parents_none.py: Python values answer to JavaScript's names (step 3)"
# Compiled code reads and writes properties by its own short ways.
./build/ziran-compile build tests/zxv/parents.js --target native -o "$work/parents"
timeout 60 "$work/parents" >"$work/parents.txt"
diff tests/zxv/parents.js.txt "$work/parents.txt"

./build/ziran-compile build tests/zxv/null_choice.c -o "$work/null-choice.zx"
timeout 60 ./build/ziran-run "$work/null-choice.zx"

./build/ziran-compile build tests/zxv/decode.c -o "$work/decode.zx"
timeout 60 ./build/ziran-run "$work/decode.zx"

./build/ziran-compile build tests/zxv/value_type.c -o "$work/kind.zx"
timeout 60 ./build/ziran-run "$work/kind.zx"
./build/ziran-compile emit-native "$work/kind.zx" --functions-only -o "$work/kind.ll"
# zxv_value_type stays one inline tag load converted to a number, no call.
grep -Eq 'sitofp i32 %res[0-9]+ to double' "$work/kind.ll"
./build/ziran-compile package "$work/kind.zx" -o "$work/kind-app"
timeout 60 ./build/ziran-run --config "$work/kind-app/launch.json"

./build/ziran-compile build tests/zxv/trace_stores.c -o "$work/trace-stores.zx"
timeout 15 ./build/ziran-run "$work/trace-stores.zx"
./build/ziran-compile package "$work/trace-stores.zx" -o "$work/trace-stores-app"
timeout 15 ./build/ziran-run --config "$work/trace-stores-app/launch.json"

./build/ziran-compile build tests/zxv/entries.c -o "$work/entries.zx"
timeout 60 ./build/ziran-run "$work/entries.zx"
./build/ziran-compile inspect "$work/entries.zx" --details > "$work/entries.json"
python3 - "$work/entries.json" <<'PYTHON'
from collections import Counter
import json
import sys

with open(sys.argv[1]) as stream:
    names = Counter(row["name"] for row in json.load(stream)["functionTable"])
for name in ("identity", "construct", "bound"):
    assert names[name] == 1, (name, names[name])
for name in ("numeric_parameter", "numeric_result"):
    assert names[name] == 2, (name, names[name])
PYTHON
./build/ziran-compile emit-native "$work/entries.zx" --functions-only -o "$work/entries.ll"
grep -q 'call void @zx_ir_rest_array(' "$work/entries.ll"
# A partial forwards its pack to CALL_SPREAD, so it must retain VARARGS.
grep -q 'call void @zx_op_VARARGS(' "$work/entries.ll"
./build/ziran-compile package "$work/entries.zx" -o "$work/entries-app"
timeout 60 ./build/ziran-run --config "$work/entries-app/launch.json"
}

crossing() {
./build/ziran-compile build tests/zxv/binary.ts -o "$work/binary.zx"
timeout 60 ./ziran run "$work/binary.zx"
./build/ziran-compile build tests/zxv/binary-call.lua -o "$work/binary-call.zx"
timeout 60 ./ziran run "$work/binary-call.zx"
./build/ziran-compile build tests/zxv/lua_arguments.lua -o "$work/lua-arguments.zx"
timeout 60 ./ziran run "$work/lua-arguments.zx"
./build/ziran-compile package "$work/lua-arguments.zx" -o "$work/lua-arguments-app"
timeout 60 ./build/ziran-run --config "$work/lua-arguments-app/launch.json"
./build/ziran-compile build tests/zxv/lua_operators.lua -o "$work/lua-operators.zx"
timeout 60 ./ziran run "$work/lua-operators.zx"
./build/ziran-compile package "$work/lua-operators.zx" -o "$work/lua-operators-app"
timeout 60 ./build/ziran-run --config "$work/lua-operators-app/launch.json"
}

lua() {
./build/ziran-compile build tests/zxv/numeric-views.lua -o "$work/numeric-views.zx"
timeout 60 ./ziran run "$work/numeric-views.zx"
./build/ziran-compile build tests/zxv/function-fields.lua -o "$work/function-fields.zx"
timeout 60 ./ziran run "$work/function-fields.zx"
./build/ziran-compile build tests/zxv/foreign-lists.lua -o "$work/foreign-lists.zx"
timeout 60 ./ziran run "$work/foreign-lists.zx"
for program in loops number-loops library-calls; do
  ./build/ziran-compile build "tests/zxv/$program.lua" -o "$work/$program.zx"
  timeout 60 ./ziran run "$work/$program.zx" >"$work/$program.txt"
  diff "tests/zxv/$program.txt" "$work/$program.txt"
done
./build/ziran-compile build tests/zxv/dynamic-compile.lua -o "$work/dynamic-compile.zx"
# Known issue in 0.12.0: load, loadstring, loadfile, dofile and string.dump
# left with the built-in Lua runtime. Until they return, the program must fail
# with exactly this error; once load is back, this becomes a plain run again.
if timeout 60 ./ziran run "$work/dynamic-compile.zx" >"$work/dynamic-compile.log" 2>&1; then
  cat "$work/dynamic-compile.log"
  echo "dynamic-compile.lua passes: loadstring is back, so run it as a normal test" >&2
  exit 1
fi
grep -q "^ziran: dynamic-compile.lua:6: attempt to call global 'loadstring' (a nil value)$" \
  "$work/dynamic-compile.log" || { cat "$work/dynamic-compile.log"; exit 1; }
echo "KNOWN dynamic-compile.lua: loadstring not available in 0.12.0"
./build/ziran-compile build tests/zxv/text-boundary.lua -o "$work/text-boundary.zx"
if (cd "$work" && timeout 60 "$repo/ziran" run "$work/text-boundary.zx") >"$work/text-boundary.log" 2>&1; then
  cat "$work/text-boundary.log"
else
  cat "$work/text-boundary.log"
  exit 1
fi
grep -q '^PASS Lua text boundaries and direct Promise receivers$' "$work/text-boundary.log"
python3 - "$work" <<'PY'
from pathlib import Path
import sys

work = Path(sys.argv[1])
assert (work / "text-boundary.txt").read_bytes() == "café😀".encode("utf-8")
assert (work / "binary-boundary.bin").read_bytes() == bytes([0, 255, 195, 169])
print("PASS actual UTF-8 and binary file bytes")
PY
}

for lane in compiler c_programs crossing lua; do
  (set -e; "$lane") >"$work/lane-$lane.log" 2>&1 &
  eval "pid_$lane=\$!"
done
failed=
for lane in compiler c_programs crossing lua; do
  eval "pid=\$pid_$lane"
  if wait "$pid"; then status=0; else status=$?; fi
  cat "$work/lane-$lane.log"
  if [ "$status" -ne 0 ]; then
    echo "FAIL zxv lane $lane (exit $status)" >&2
    failed=1
  fi
done
[ -z "$failed" ]
