#!/bin/sh
# Prints the ftlc command when it can build this SDK's self-contained tools: version
# 0.4.28 or later for x86-64 Linux. Prints nothing otherwise.
version=$(ftlc --version 2>/dev/null) || exit 0
case "$version" in "ftlc "*" (x64-linux)"*) ;; *) exit 0 ;; esac
version=${version#ftlc }
version=${version%% *}
oldest=$(printf '%s\n' 0.4.28 "$version" | sort -V | head -n 1)
[ "$oldest" != 0.4.28 ] || echo ftlc
