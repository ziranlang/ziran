#!/bin/sh
# check-cost: 750
set -eu
ziran=$1
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS
repo=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
mkdir -p "$repo/build/tests"
work=$(mktemp -d "$repo/build/tests/float-text.XXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
export TMPDIR="$work"
# Reuse the normal Go cache; the fixture itself stays in this repository.
go run "$repo/tests/float_text_oracle.go" > "$work/float_text_cases.zi"
run_bundle() {
    result=$("$@")
    if test "$result" != 0; then
        printf '%s\n' "$result"
        exit 1
    fi
}
"$ziran" check --root "$work" --module-path "$repo/tests/spec" --module-path "$repo/std" "$work/float_text_cases.zi"
"$ziran" ir --root "$work" --module-path "$repo/tests/spec" --module-path "$repo/std" -o "$work/ir" "$work/float_text_cases.zi"
for form in source saved; do
    if test "$form" = source; then
        input="$work/float_text_cases.zi"
        set -- --root "$work" --module-path "$repo/tests/spec" --module-path "$repo/std"
    else
        input="$work/ir/float_text_cases.zir"
        set -- --root "$work/ir" --module-path "$work/ir"
    fi
    "$ziran" bundle "$@" --entry float_text_cases:NativeMain -o "$work/$form.zx" "$input"
    for target in c go; do
        output="$work/$form-$target"
        if test "$target" = go; then
            "$ziran" build "$@" --target=go --pkg main --exe --entry float_text_cases:NativeMain -o "$output" "$input"
            if test "$form" = source; then GO111MODULE=off go run "$output"/*.go; fi
        else
            "$ziran" build "$@" --target=c --exe --entry float_text_cases:NativeMain -o "$output" "$input"
            if test "$form" = source; then "$output/float_text_cases"; fi
        fi
    done
done
# The source and saved bundles are the same bytes, so one run covers both.
cmp "$work/source.zx" "$work/saved.zx"
for target in c go; do
    if test "$target" = c; then patterns='*.c *.h'; else patterns='*.go'; fi
    (cd "$work/source-$target" && ls $patterns) > "$work/source-$target.files"
    (cd "$work/saved-$target" && ls $patterns) > "$work/saved-$target.files"
    cmp "$work/source-$target.files" "$work/saved-$target.files"
    test -s "$work/source-$target.files"
    while read -r file; do
        cmp "$work/source-$target/$file" "$work/saved-$target/$file"
    done < "$work/source-$target.files"
done
run_bundle "$ziran" run "$work/source.zx"
echo 'float text and JSON: edge, every binade boundary, seeded random and long decimal parity passed on C/Go/bundles from source, and saved IR generated the same bundle, C and Go'
