#!/bin/sh
set -eu
ziran=${1:?pass the native Ziran launcher}
tool=$(dirname -- "$ziran")/zi2zir
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
cd "$repo"
mkdir -p "$repo/build/tests"
work=$(mktemp -d "$repo/build/tests/package-map-probe.XXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS
entry=package_map_concurrency_probe
"$ziran" ir --root tests --module-path cmd --module-path std -o "$work/ir" "tests/$entry.zi"
for form in source saved; do
    if test "$form" = source; then
        input=$repo/tests/$entry.zi
        set -- --root tests --module-path cmd --module-path std
    else
        input=$work/ir/$entry.zir
        set -- --root "$work/ir" --module-path "$work/ir"
    fi
    output=$work/$form-c
    "$ziran" build "$@" --target=c --no-main --entry "$entry:main" -o "$output" "$input"
    "${CC:-cc}" -O2 -std=c11 -I"$repo/include" "$output"/*.c -o "$output/probe" -lcrypto -lm
    "$ziran" run --target=c --root "$repo/tests" "$repo/tests/package_map_concurrency_cases.zi" -- \
        "$output/probe" "" "$tool"
done

mkdir -p "$work/app" "$work/dependency"
cat > "$work/app/main.zi" <<'ZI'
Button :: #import "kit/tsx/button"
#program_export
main :: () -> s32 { return cast(s32)Button.Answer() }
ZI
cat > "$work/dependency/button_view.tsx" <<'TS'
export function Answer(): number { return 42; }
TS
map=$work/profile.tsv
std=${ZIRAN_STD:-$repo/std}
{
    printf "P\troot\t%s\nP\tstd\t%s\nP\tkit\t%s\n" "$work/app" "$std" "$work/dependency"
    for module in "$std"/*.zi; do
        name=${module##*/}
        name=${name%.zi}
        printf "M\tstd\t%s\t%s\n" "$name" "$module"
    done
    printf "D\troot\tkit/tsx/button\tkit\tbutton_view\nM\tkit\tbutton_view\t%s\n" "$work/dependency/button_view.tsx"
} > "$map"
relative=${map#"$repo/"}
"$ziran" bundle --package-map "$relative" --root "$work/app" --entry main:main \
    -o "$work/mapped.zx" "$work/app/main.zi"
test "$("$ziran" run --backend engine "$work/mapped.zx")" = 42
if ZIRAN_PACKAGE_MAP=$map "$ziran" check --root "$work/app" "$work/app/main.zi" > "$work/unmapped" 2>&1; then
    exit 1
fi
if "$ziran" check --diagnostics=json --package-map "$work/missing.tsv" > "$work/diagnostic" 2>&1; then
    exit 1
fi
grep -Fq 'package.map_missing' "$work/diagnostic"
grep -Fq "$work/missing.tsv" "$work/diagnostic"
if "$ziran" check --diagnostics=json --package-map "$relative" --project > "$work/diagnostic" 2>&1; then
    exit 1
fi
grep -Fq 'package.map_with_project' "$work/diagnostic"
