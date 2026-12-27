#!/bin/sh
set -eu
cd "$(dirname "$0")"
exec ./ziran run ../../waozi/habits/app.tsx
