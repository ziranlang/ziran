#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

bin=build/tao-bench
bundle=build/counter.tao
test -x "$bin" || { echo "run 'make bench' first" >&2; exit 1; }
test -f "$bundle" || { echo "run 'make bundle' first" >&2; exit 1; }

samples=$(mktemp)
trap 'rm -f "$samples"' EXIT

for _ in 1 2 3 4 5; do
    base=$("$bin" "$bundle" 0 | awk '{ print $2 }')
    line=$("$bin" "$bundle" 100000)
    clicks=$(printf '%s\n' "$line" | awk '{ print $1 }')
    cpu=$(printf '%s\n' "$line" | awk '{ print $2 }')
    awk -v base="$base" -v cpu="$cpu" -v n="$clicks" \
        'BEGIN { printf "%.6f\n", (cpu - base) / n }' >> "$samples"
    printf '%s\n' "$line"
done

printf 'adjusted samples (us/click):\n'
cat "$samples"
sort -n "$samples" | awk 'NR == 3 { printf "median %.6f us/click\n", $1 }'
