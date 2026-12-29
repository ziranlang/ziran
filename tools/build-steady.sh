#!/bin/sh
# build-steady.sh [--target TARGET] OUTPUT INPUT... -- COMMAND...
# Runs COMMAND, which writes OUTPUT, again when an input changed meanwhile: its
# parts could have been compiled from different versions of one header. OUTPUT
# gets the time of the start, so make also sees any later change.
#
# With --target, OUTPUT then becomes TARGET. Builds of one TARGET take turns, and
# one that waited uses the file the other made if it would make the same: with the
# same command, from the same inputs, none of them changed since. The lock file
# beside TARGET records which command made which file. Make's -B always builds.
target=
if [ "$1" = --target ]; then
  target=$2
  shift 2
fi
output=$1
shift
inputs=
while [ "$1" != -- ]; do
  inputs="$inputs $1"
  shift
done
shift

steady() {
  for attempt in 1 2 3; do
    # The file system's clock, which also dates the inputs.
    touch "$output" && start=$(stat -c %.9Y "$output") || return
    "$@" || return
    changed=$(find -L $inputs -prune -newermt "@$start") || return
    if [ -z "$changed" ]; then
      touch -d "@$start" "$output"
      return
    fi
  done
  echo "sources changed during the build, run it again:" $changed >&2
  return 1
}

# What decides the contents of OUTPUT, whose own name differs in every build.
command_key() {
  {
    printf '%s\n' "$PWD" "$CPATH" "$C_INCLUDE_PATH" "$LIBRARY_PATH" "$COMPILER_PATH"
    command -v "$1"
    printf '%s\n' $inputs --
    for argument; do
      [ "$argument" != "$output" ] || argument=OUTPUT
      printf '%s\n' "$argument"
    done
  } | sha256sum
}

# The C locale, since others write the fraction of the time with a comma.
identity() {
  LC_ALL=C stat -c '%i %s %.9Y' "$1"
}

current() {
  case ${MAKEFLAGS%% *} in *B*) return 1 ;; esac
  [ -s "$target" ] && [ "$(cat "$lock")" = "$key $(identity "$target")" ] || return
  changed=$(find -L $inputs -prune -newer "$target") && [ -z "$changed" ]
}

if [ -z "$target" ]; then
  steady "$@"
  exit
fi

lock=$(dirname "$target")/.$(basename "$target").lock
trap 'rm -f "$output"' EXIT
trap 'exit 130' INT
trap 'exit 143' HUP TERM
exec 9<>"$lock"
flock 9 || exit
key=$(command_key "$@") || exit
if current; then
  exit 0
fi
# The command does not inherit the lock, so nothing it leaves running holds it.
steady "$@" 9>&- || exit
if ! [ -s "$output" ]; then
  echo "$target: the build wrote no data" >&2
  exit 1
fi
# Recorded first: a build that stops in between leaves a record of no TARGET.
printf '%s\n' "$key $(identity "$output")" >"$lock" && mv -f "$output" "$target"
