"""Check that a package kept the resource numbers its ZX image was compiled with.

python3 android/resource_ids.py AAPT2 APK IDS
"""
from pathlib import Path
import re
import subprocess
import sys

aapt, package, ids = sys.argv[1:]
table = {f'{kind}/{name}': int(number, 16) for number, kind, name in re.findall(
    r'^\s*resource (0x[0-9a-f]+) (?:[\w.]+:)?(\w+)/([\w.]+)',
    subprocess.check_output([aapt, 'dump', 'resources', package], text=True), re.MULTILINE)}
for line in Path(ids).read_text().splitlines():
    name, number = re.fullmatch(r'[\w.]+:(\w+/\w+) = (0x[0-9a-f]+)', line).groups()
    if table.get(name) != int(number, 16):
        raise SystemExit(f'{package} numbers {name} {table.get(name)}, but its image uses {number}')
