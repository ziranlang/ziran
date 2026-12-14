"""Fetch pinned runtime artifacts, or use verified local copies."""

import hashlib
from pathlib import Path
import shutil
from urllib.request import urlopen


def artifact(path, url, digest, local=None):
    if local:
        shutil.copyfile(Path(local), path)
    else:
        with urlopen(url, timeout=60) as response, path.open('wb') as output:
            shutil.copyfileobj(response, output)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f'Unexpected checksum for {url}')
    return path
