#!/bin/sh
# Runs `ziran cc`, Ziran's own C compiler, with the given arguments. Make builds this SDK's
# self-contained tools with it when asked: make SELF=1, or ZIRAN_SELF=1 in the environment
# or in ~/.config/ziran/build.mk.
#
# That takes a ziran-compile from before: the one that ZIRAN_FIRST names, or one that CC
# builds once, in build/tools/first. It stays while the sources change, so a mistake in
# them cannot stop the next build. Count `first` up when the sources need a newer one, and
# after a correction of the machine code that it writes: it keeps the mistake otherwise.
# `tools/ziran-cc.sh --check` builds nothing. It prints why this host cannot run it, or
# nothing when it can.
first=1
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd) || exit

if [ "$(uname -s)/$(uname -m)" != Linux/x86_64 ]; then
  reason="ziran cc runs only on x86-64 Linux"
fi
if [ "${1:-}" = --check ]; then
  echo "${reason:-}"
  exit
fi

fail() {
  echo "$1. Build with SELF=0 to use another compiler." >&2
  exit 1
}

[ -z "${reason:-}" ] || fail "$reason"
tool=${ZIRAN_FIRST:-}
if [ -z "$tool" ]; then
  tools=$root/build/tools/first
  tool=$tools/ziran-compile
  ready() {
    [ -x "$tool" ] && [ "$(cat "$tool.from" 2>/dev/null)" = "$first" ]
  }
  if ! ready; then
    mkdir -p "$tools" && exec 9<"$tools" && flock 9 || fail "cannot write to $tools"
  fi
  # Another build may have made it meanwhile.
  if ! ready; then
    folder=$tools/unfinished
    rm -rf "$folder"
    trap 'rm -rf "$folder"' EXIT
    mkdir "$folder" || fail "cannot write to $tools"
    echo "Building the first ziran-compile with ${CC:-cc}, once" >&2
    env -u MAKEFLAGS -u MFLAGS -u MAKELEVEL make -s -j 4 -C "$root" SELF=0 TCC=0 CC="${CC:-cc}" \
      BUILD_DIR="$folder" "$folder/ziran-compile" >&2 9>&- &&
      mv -f "$folder/ziran-compile" "$tool" && echo "$first" >"$tool.from" ||
      fail "cannot build the first ziran-compile with ${CC:-cc}"
    rm -rf "$folder"
    trap - EXIT
  fi
  exec 9>&-
fi
ZIRAN_ROOT=$root exec "$tool" cc "$@"
