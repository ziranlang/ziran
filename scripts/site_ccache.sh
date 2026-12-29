#!/usr/bin/env bash
# Emscripten starts one Clang process per source. The web host builder reads
# each dependency rule on stdout, but ccache needs a file to save and replay it.
set -eu
args=("$@")
for i in "${!args[@]}"; do
  if [[ ${args[i]} == -MF && ${args[i+1]-} == - ]]; then
    deps=$(mktemp "${TMPDIR:-/tmp}/ziran-gallery-XXXXXXXX.d")
    trap 'rm -f -- "$deps"' EXIT
    args[i+1]=$deps
    ccache "${args[@]}"
    cat "$deps"
    exit 0
  fi
done
exec ccache "$@"
