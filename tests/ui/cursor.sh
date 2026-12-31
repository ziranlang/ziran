#!/bin/bash
# Exercise the production Linux runner exclusively inside a fresh Xvfb.
set -eu
cd "$(dirname "$0")/../.."
unset DISPLAY WAYLAND_DISPLAY XAUTHORITY DBUS_SESSION_BUS_ADDRESS
export HARMONY_DESKTOP_RECOVERY=0 ZIRAN_ROOT="$PWD"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build/ziran-compile build tests/ui/cursor.tsx -o "$tmp/cursor.zx"
build/ziran-compile build tests/ui/cursor_windows.tsx -o "$tmp/windows.zx"
cc -Wall -Wextra tests/ui/cursor.c -o "$tmp/probe" -lX11 -lXfixes -lXtst
tools/private-display bash -ec '
  build/ziran-run "$1/cursor.zx" &
  app=$!
  trap "kill $app; wait $app || true" EXIT
  window=$(timeout 15 xdotool search --sync --onlyvisible --name "^Cursor ready$")
  "$1/probe" "$window"
' bash "$tmp"
tools/private-display bash -ec '
  build/ziran-run "$1/windows.zx" &
  app=$!
  trap "kill $app; wait $app || true" EXIT
  main=$(timeout 15 xdotool search --sync --onlyvisible --name "^Cursor main$")
  xdotool mousemove --window "$main" 100 25 click 1
  panel=$(timeout 15 xdotool search --sync --onlyvisible --name "^Cursor panel$")
  # The picture window has the title of the main one.
  for _ in $(seq 50); do
    picture=$(xdotool search --onlyvisible --name "^Cursor main$" | grep -vx "$main" || true)
    [ -z "$picture" ] || break
    sleep .1
  done
  "$1/probe" "$panel" "$picture"
' bash "$tmp"
