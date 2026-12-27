#!/bin/sh
# Run at the SDK root after building zx-runtime/build/libzx.a.
set -eu
host=${1:-../../waozi/werkzeug/build/werk}
bench=tests/benchmarks/applications/shared-module-memory
program=$(mktemp "${TMPDIR:?}/static-layout.XXXXXXXX")
trap 'rm -f "$program"' EXIT
cc -O2 -DZX_PORTABLE -Izx-runtime/src -Izx-runtime/.deps/spec/src \
  "$bench/static_layout.c" zx-runtime/src/zx/context.c zx-runtime/build/libzx.a -lm -o "$program"
python3 - "$program" "$host" <<'PY'
import subprocess as sp
import sys
program, host = sys.argv[1:]
symbol, = [s.split() for s in sp.check_output(['nm', '-S', host], text=True).splitlines()
           if s.endswith(' r zx_image') or s.endswith(' R zx_image')]
address, size = (int(x, 16) for x in symbol[:2])
for line in sp.check_output(['readelf', '-Wl', host], text=True).splitlines():
    parts = line.split()
    if parts[:1] == ['LOAD'] and parts[6:-1] == ['R']:
        offset, start, length = (int(parts[i], 16) for i in (1, 2, 4))
        if start <= address and address + size <= start + length:
            sp.run([program, host, str(offset + address - start), str(size)], check=True)
            break
else:
    raise ValueError('expected a read-only load segment containing zx_image')
PY
