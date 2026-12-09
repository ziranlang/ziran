#!/bin/sh
set -eu
cd "$(dirname "$0")"
exec sh tools/native-env ./ziran run apps/waozi/habits/app.tsx
