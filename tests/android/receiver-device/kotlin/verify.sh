#!/bin/bash
set -euo pipefail
# Either broadcast queue can run first. Both must start before either finishes.
{
    head -n 3 "$1"
    sed -n '4,5p' "$1" | sort
    sed -n '6,7p' "$1" | sort
    tail -n +8 "$1"
} | diff -u /dev/fd/3 - 3<<'EXPECTED'
cold FIRE
warm CHECK
warm Hue
Alarm start
Hue start
Alarm done
Hue done
expired
recovered
EXPECTED
