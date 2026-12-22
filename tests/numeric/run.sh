#!/bin/sh
# Numeric text conversion in the C locale and in a comma display locale.
# Set CC to a MinGW compiler on Windows: msvcrt.dll and UCRT builds take
# different paths through src/numeric_text.h.
set -eu
cd "$(dirname "$0")/../.."

work=$(mktemp -d /tmp/ziran-numeric.XXXXXX)
trap 'rm -rf "$work"' EXIT

"${CC:-cc}" -std=gnu11 -Wall -Wextra -Isrc -o "$work/locale" tests/numeric/locale.c
"$work/locale" de_DE.UTF-8 de_DE fr_FR.UTF-8 es_ES.UTF-8 es_PY.UTF-8 German_Germany.1252 German
