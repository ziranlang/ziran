"""Stream the pinned React Native declarations without installing the package."""
import json
from pathlib import Path
import sys
import tarfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'conformance'))
from corpus import fetch

url = 'https://registry.npmjs.org/react-native/-/react-native-0.88.1.tgz'
digest = '092228927de1b20001001f3bf1f494bd4bac5fff60da83f796655dc7b784489a'
files = {}
with tarfile.open(fetch(url, digest), 'r|gz') as archive:
    for item in archive:
        path = item.name.removeprefix('package/')
        if item.isfile() and path.startswith('types_generated/') and path.endswith('.d.ts'):
            files[path] = archive.extractfile(item).read().decode()
print(json.dumps(files))
