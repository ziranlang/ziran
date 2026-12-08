#!/bin/sh
set -eu
cd "$(dirname "$0")"
exec ./ziran run apps/waozi/habits/app.tsx
