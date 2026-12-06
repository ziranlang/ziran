#!/bin/sh
set -e
cd "$(dirname "$0")"
make

watch_pack() {
    src=$1
    out=$2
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

run_source() {
    src=$1
    base=$(basename "$src")
    base=${base%.tsx}
    base=${base%.ts}
    out="build/$base.tao"
    if [ ! -f "$out" ] || [ "$src" -nt "$out" ]; then
        build/pack "$src" -o "$out"
    fi
    watch_pack "$src" "$out" &
    WPID=$!
    trap 'kill "$WPID" 2>/dev/null || true' INT TERM
    trap 'kill "$WPID" 2>/dev/null || true' EXIT
    build/app-x11 "$out"
    exit 0
}

if [ "$#" -gt 0 ]; then
    case "$1" in
        *.tao) exec build/app-x11 "$1" ;;
        *) run_source "$1" ;;
    esac
fi

files=$(ls examples/*.tsx examples/*.ts 2>/dev/null || true)
if [ -z "$files" ]; then
    echo "no examples found in examples/" >&2
    exit 1
fi

mode() {
    base=$(basename "$1")
    base=${base%.tsx}
    base=${base%.ts}
    out="build/$base.tao"
    if build/pack "$1" -o "$out" >/dev/null 2>&1; then
        echo bundle
    else
        echo none
    fi
}

runnable=""
pending=""
for f in $files; do
    if [ "$(mode "$f")" != none ]; then
        runnable="$runnable $f"
    else
        pending="$pending $f"
    fi
done
files="$runnable$pending"

n=0
echo "Examples:"
for f in $files; do
    n=$((n + 1))
    if [ "$(mode "$f")" != none ]; then
        note="runnable"
    else
        note="cannot pack"
    fi
    printf '  %d) %-20s %s\n' "$n" "$(basename "$f")" "$note"
done

printf 'Choose [1-%d]: ' "$n"
if ! read choice; then
    echo >&2
    exit 1
fi

case "$choice" in
    ''|*[!0-9]*)
        echo "invalid choice" >&2
        exit 1
        ;;
esac
if [ "$choice" -lt 1 ] || [ "$choice" -gt "$n" ]; then
    echo "invalid choice" >&2
    exit 1
fi

i=0
for f in $files; do
    i=$((i + 1))
    if [ "$i" -eq "$choice" ]; then
        if [ "$(mode "$f")" = none ]; then
            echo "$(basename "$f") cannot be packed." >&2
            exit 1
        fi
        run_source "$f"
    fi
done
