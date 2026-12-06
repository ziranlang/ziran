#!/bin/sh
set -e
cd "$(dirname "$0")"

src=apps/habits/habits.tsx
out=build/habits.tao

[ -f "$src" ] || { echo "missing $src" >&2; exit 1; }
make

watch_pack() {
    last=$(stat -c '%y:%s' "$src" 2>/dev/null || true)
    while sleep 0.25; do
        now=$(stat -c '%y:%s' "$src" 2>/dev/null || true)
        [ "$now" = "$last" ] && continue
        if build/pack "$src" -o "$out.tmp" >/dev/null 2>&1; then
            mv "$out.tmp" "$out"
            last=$now
        fi
    done
}

build/pack "$src" -o "$out"
watch_pack &
WPID=$!
trap 'kill "$WPID" 2>/dev/null || true' INT TERM
trap 'kill "$WPID" 2>/dev/null || true' EXIT
build/app-x11 "$out"
