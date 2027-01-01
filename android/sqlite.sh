#!/bin/sh
# Get the SQLite source that the Android hosts are built with.
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
. "$root/tools/kept.sh"
digest=92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30
keep_in "$1"
if is_kept sqlite3.c "$digest"; then exit 0; fi
start_work
archive=$work/sqlite.zip
curl -fsSL -o "$archive" "${ZIRAN_SQLITE_URL:-https://sqlite.org/2026/sqlite-amalgamation-3540100.zip}"
actual=$(openssl dgst -sha3-256 "$archive" | awk '{print $NF}')
if [ "$actual" != "$digest" ]; then
    echo "sqlite amalgamation SHA3-256 mismatch: $actual" >&2
    exit 1
fi
# The header comes first, since the note of the source stands for both.
for member in sqlite3.h sqlite3.c; do
    unzip -q -j "$archive" "*/$member" -d "$work"
    keep "$work/$member" "$member" "$digest"
done
echo 'sqlite amalgamation 3.54.1 verified'
