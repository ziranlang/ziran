#!/bin/sh
# private-display creates this display exclusively for the native fixture. Manage its
# windows using EWMH and direct keyboard events, without touching the pointer.
set -eu
[ "$HARMONY_DESKTOP_RECOVERY" = 0 ] && [ -n "$DISPLAY" ] || exit 1
config=$(mktemp -d)
cleanup() {
    for pid in ${focus:-} ${game:-} ${wm:-}; do
        kill "$pid" 2>/dev/null || true
        if kill -0 "$pid" 2>/dev/null; then sleep .05; kill -KILL "$pid" 2>/dev/null || true; fi
        wait "$pid" 2>/dev/null || true
    done
    rm -rf "$config"
}
trap cleanup EXIT
trap 'exit 1' INT TERM
XDG_RUNTIME_DIR="$config" XDG_CONFIG_HOME="$config" XDG_CACHE_HOME="$config" xfwm4 --compositor=off --sm-client-disable &
wm=$!
i=0
until xprop -root _NET_SUPPORTING_WM_CHECK | grep -q 'window id'; do
    kill -0 "$wm" && [ "$i" -lt 100 ] || exit 1
    i=$((i+1))
    sleep .05
done
timeout --kill-after=2s 40s "$1" &
game=$!
attention=''
while kill -0 "$game" 2>/dev/null; do
    for window in $(xdotool search --onlyvisible --name 'coverage (dialog|attention)$' 2>/dev/null || true); do
        if xprop -id "$window" _ZIRAN_LOVE_MESSAGE_BOX 2>/dev/null | grep -Eq '"(info|warning|error)"'; then
            xdotool keydown --window "$window" Escape 2>/dev/null || true
            xdotool keyup Escape 2>/dev/null || true
        elif [ -z "$attention" ]; then
            xmessage -title 'Focus target' -timeout 2 'Focus target' &
            focus=$!
            attention=$window
        fi
    done
    if [ -n "$attention" ] && [ -z "${seen:-}" ]; then
        if LC_ALL=C xprop -id "$attention" WM_HINTS 2>/dev/null | grep -qi "urgency hint"; then
            seen=1
            kill "$focus" 2>/dev/null || true
        fi
    fi
    sleep .04
done
wait "$game"
if [ -z "${seen:-}" ]; then
    echo 'Missing window attention request' >&2
    exit 1
fi
