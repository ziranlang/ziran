#!/bin/bash
# Exercise the production Linux runner exclusively inside a fresh Xvfb.
set -eu
cd "$(dirname "$0")/../.."
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS
export HARMONY_DESKTOP_RECOVERY=0 ZIRAN_ROOT="$PWD"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build/ziran-compile build tests/ui/cursor.tsx -o "$tmp/cursor.zx"
cc -Wall -Wextra tests/ui/cursor.c -o "$tmp/probe" -lX11 -lXfixes -lXtst
tools/private-display bash -ec '
  build/ziran-run "$1/cursor.zx" &
  app=$!
  trap "kill $app; wait $app || true" EXIT
  window=$(timeout 15 xdotool search --sync --onlyvisible --name "^Cursor ready$")
  "$1/probe" "$window"
' bash "$tmp"
