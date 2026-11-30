#!/bin/sh
set -eu
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
ziran=$1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM

cat > "$work/opaque.zi" <<'ZI'
Node :: struct { bytes: [2]u8 }
native :: #system_library "libc";
GetNode :: () -> *Node #foreign native "get_node";
Bad :: () -> s32 {
    pointer := GetNode()
    view := TextView(pointer.bytes[:])
    return cast(s32)view[0]
}
ZI
cat > "$work/alias.zi" <<'ZI'
Node :: struct { bytes: [2]u8 }
Bad :: (pointer: *Node) -> s32 {
    alias := pointer
    view := TextView(alias.bytes[:])
    pointer.bytes[0] = cast(u8)98
    return cast(s32)view[0]
}
ZI
cat > "$work/readonly_call.zi" <<'ZI'
Bytes :: (text: string) -> *u8 { return *text[0] }
Write :: (data: *u8) { data[0] = cast(u8)98 }
Bad :: () { Write(Bytes("literal")) }
ZI
cat > "$work/readonly_slice.zi" <<'ZI'
Bytes :: (text: string) -> *u8 { return *text[0] }
Bad :: () {
    pointer := Bytes("literal")
    alias := pointer
    bytes := alias[0:3]
    bytes[0] = cast(u8)98
}
ZI
for fixture in opaque alias readonly_call readonly_slice; do
    if "$ziran" check --checks --diagnostics=json --root "$work" "$work/$fixture.zi" \
        > "$work/stdout" 2> "$work/diagnostics.jsonl"; then
        echo "unsafe $fixture text access was accepted" >&2
        exit 1
    fi
    "$ziran" run --target=c --root "$repo/tests" "$repo/tests/json_assertions.zi" -- code "$work/diagnostics.jsonl" check.slice_lifetime
done

cat > "$work/safe.zi" <<'ZI'
Node :: struct { bytes: [2]u8; result: s32 }
Read :: (pointer: *Node) -> s32 {
    alias := pointer
    {
        view := TextView(alias.bytes[:])
        if view != "ab" { return 1 }
        pointer.result = 42
    }
    pointer.bytes[0] = cast(u8)99
    return pointer.result
}
#program_export
Answer :: () -> s32 {
    node: Node
    node.bytes[0] = 97
    node.bytes[1] = 98
    return Read(*node)
}
ZI
"$ziran" ir --root "$work" -o "$work/ir" "$work/safe.zi"
for input in "$work/safe.zi" "$work/ir/safe.zir"; do
    "$ziran" check --root "$work" "$input"
    "$ziran" bundle --root "$work" --entry safe:Answer -o "$work/safe.zx" "$input"
    test "$("$ziran" run "$work/safe.zx")" = 42
done
