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
cc "$(dirname "$0")/../raylib/drop.c" -lX11 -o "$config/drop"
printf 'hello\000\377drop\n' > "$config/love-drop#1.bin"
uri=$(python3 -c 'from pathlib import Path; import sys; print(Path(sys.argv[1]).resolve().as_uri())' "$config/love-drop#1.bin")
timeout --kill-after=2s 40s "$1" &
game=$!
attention=''
while kill -0 "$game" 2>/dev/null; do
    if [ -z "${dropped:-}" ]; then
        target=$(xdotool search --onlyvisible --name '^Love drop fixture$' 2>/dev/null | head -1)
        if [ -n "$target" ]; then
            timeout 5 "$config/drop" "$target" "$(printf '%s\r\n' "$uri")"
            dropped=1
        fi
    fi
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
