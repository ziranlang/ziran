#!/bin/sh
# build-steady.sh OUTPUT INPUT... -- COMMAND...
# Runs COMMAND, which writes OUTPUT, again when an input changed meanwhile: its
# parts could have been compiled from different versions of one header. OUTPUT
# gets the time of the start, so make also sees any later change.
output=$1
shift
inputs=
while [ "$1" != -- ]; do
  inputs="$inputs $1"
  shift
done
shift
for attempt in 1 2 3; do
  # The file system's clock, which also dates the inputs.
  touch "$output" && start=$(stat -c %.9Y "$output") || exit
  "$@" || exit
  changed=$(find -L $inputs -prune -newermt "@$start") || exit
  if [ -z "$changed" ]; then
    touch -d "@$start" "$output"
    exit
  fi
done
echo "sources changed during the build, run it again:" $changed >&2
exit 1
