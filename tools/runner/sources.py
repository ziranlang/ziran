"""Source-only provider sets for the two standalone desktop builds."""
import json
from pathlib import Path
import sys

# make and sh read this list, also on Windows.
sys.stdout.reconfigure(newline="\n")
for manifest in map(Path, sys.argv[2:]):
    descriptor = json.loads(manifest.read_text())
    target = descriptor.get(sys.argv[1], {})
    for section in (descriptor, target, target.get('load', {})):
        for source in section.get('sources', []):
            print((manifest.parent / source).as_posix())
