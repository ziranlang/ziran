#!/usr/bin/env python3
"""Reject Android image reuse across immutable distribution/capability builds."""
import json
from pathlib import Path
import re
import sys

image, edition, enabled = sys.argv[1:]
if edition not in ('direct','fdroid','gplay','unknown') or enabled not in ('0','1'):
    raise SystemExit('Invalid distribution/capability build input')
pattern = re.compile(rb'\{"version":1,"edition":"(?:direct|fdroid|gplay|unknown)","waltPay":(?:true|false)\}')
found = []
with Path(image).open('rb') as handle:
    tail = b''
    seen = set()
    offset = 0
    while chunk := handle.read(1024 * 1024):
        data = tail + chunk
        for match in pattern.finditer(data):
            position = offset - len(tail) + match.start()
            if position not in seen:
                found.append(json.loads(match.group()))
                seen.add(position)
        offset += len(chunk)
        tail = data[-128:]
expected = dict(version=1, edition=edition, waltPay=edition == 'direct' and enabled == '1')
if found != [expected]:
    raise SystemExit('Image distribution/capability differs from Android package; rebuild from source')
