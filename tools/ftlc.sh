#!/bin/sh
# Runs FTLC, the C compiler of this SDK's self-contained tools, with the given arguments.
# An ftlc on PATH is used from version 0.4.28. Without one, that version is downloaded
# once into the user's cache and checked. It never compiles with anything else.
version=0.4.28
digest=aa745a5c199ed656c109e4dc41fb6d251168a2a8b29cbc4eab0aae382271665c

found=$(ftlc --version 2>/dev/null) || found=
case "$found" in
  "ftlc "*" (x64-linux)"*)
    found=${found#ftlc }
    found=${found%% *}
    if [ "$(printf '%s\n' "$version" "$found" | sort -V | head -n 1)" = "$version" ]; then
      exec ftlc "$@"
    fi
    ;;
esac

fail() {
  echo "ftlc: $1. Install FTLC $version or later (https://rysana.com/ftlc), or pass CC=<compiler> to make." >&2
  exit 1
}

cache=${XDG_CACHE_HOME:-${HOME:?ftlc: HOME is not set}/.cache}/ziran/ftlc
tool=$cache/ftlc-$version
if [ ! -x "$tool" ]; then
  mkdir -p "$cache" || fail "cannot write to $cache"
  partial=$(mktemp "$cache/.ftlc.XXXXXXXX") || fail "cannot write to $cache"
  trap 'rm -f "$partial"' EXIT
  url=https://rysana.com/ftlc/releases/$version/ftlc-x64-linux
  echo "Downloading FTLC $version" >&2
  curl -qfsSL --proto =https --retry 2 --connect-timeout 20 --user-agent ziran -o "$partial" "$url" ||
    fail "cannot download $url"
  echo "$digest  $partial" | sha256sum -c - >/dev/null 2>&1 || fail "$url is not the expected file"
  chmod u+x "$partial" && mv -f "$partial" "$tool" || fail "cannot write to $cache"
  trap - EXIT
fi
exec "$tool" "$@"
