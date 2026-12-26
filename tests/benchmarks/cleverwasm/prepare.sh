#!/bin/sh
# Run from the Ziran root. Build all third-party tools outside the checkout.
set -eu
here=$(dirname "$0")
work=$(realpath "${1:?supply an empty scratch directory}")
shift
if [ "$#" -gt 1 ] || { [ "$#" -eq 1 ] && [ "$1" != --inputs-only ]; }; then
  echo 'Usage: prepare.sh EMPTY_DIRECTORY [--inputs-only]' >&2
  exit 2
fi
test "$(uname -sm)" = 'Linux x86_64'
test -d "$work" && test -z "$(ls -A "$work")" || {
  echo 'Expected an empty scratch directory' >&2
  exit 1
}
fetch() {
  curl -fLsS --retry 3 --retry-all-errors "$1" -o "$work/$2.tar.gz"
  printf '%s  %s\n' "$3" "$work/$2.tar.gz" | sha256sum --check
  mkdir "$work/$2"
  tar -xzf "$work/$2.tar.gz" --strip-components=1 -C "$work/$2"
}
fetch https://codeload.github.com/cleverlang/clever-wasm/tar.gz/cbfb4f91e87743de56dfb0b502912af7e0beee0c upstream \
  ba01798a15b17bf09b4e73c371527fd2107a47460010d1be69514113dbf34bec
fetch https://codeload.github.com/wasm-fyi/wasm.fyi/tar.gz/3756a7903f2264a7c1895a33ae2d6ef412fa23b8 suite \
  7a8ca909c6495149ce48a64f57689f2db5b92def34bef820136410a0fcf87243
fetch https://github.com/cleverlang/cleverlang/releases/download/v0.3.0/clever-0.3.0-linux-x86_64.tar.gz compiler \
  6d893d63ff084882714215c791c977895a7525a8bdf8a16814d6be67a6e72fdf
npm install --prefix "$work/tooling" --ignore-scripts --no-audit --no-fund --no-package-lock wabt@1.0.39
export PATH="$work/tooling/node_modules/.bin:$PATH"
if [ "$#" -eq 0 ]; then
  sh "$here/reference.sh" "$work"
fi
python3 -B "$here/build.py" "$work" "$@"
