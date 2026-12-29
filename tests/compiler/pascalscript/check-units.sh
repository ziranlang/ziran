#!/usr/bin/env bash
# Preprocess here so a compatible runner only needs a C compiler and stdin.
set -euo pipefail
cd "$(dirname "$0")/../../../src/compiler"
frontend=frontends/pascalscript
cc -std=gnu11 -E "$frontend/parser.c" |
    "$@" cc -std=gnu11 -O2 -Wall -Wextra -Werror -x c -c -o /dev/null -
echo 'Pascal Script parser compiled'

for test in lexer registration bindings; do
    unit=ps_lexer
    if [ "$test" = bindings ]; then
        unit=ps_bindings
    fi
    printf '#include "%s"\n' core/arena.c core/diagnostics.c "$frontend/$unit.c" "$frontend/tests/$test.c" |
        cc -std=gnu11 -E -x c - |
        "$@" sh -eu -c '
            tmp=$(mktemp -d)
            cleanup_fixture() { rm -rf -- "$tmp"; }
            trap cleanup_fixture EXIT
            cd "$tmp"
            mkdir parts
            unset ZIRAN_PS_INCLUDE ZIRAN_PS_BINDINGS
            cc -std=gnu11 -O2 -x c - -lm -o test
            ./test
            if [ "$1" = lexer ]; then
                ZIRAN_PS_INCLUDE=.. ./test
            fi
        ' sh "$test"
    echo "$test passed"
done
