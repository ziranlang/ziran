#!/usr/bin/env python3
"""Pin the complete LÖVE 11.5 API inventory (functions, callbacks, methods, enums)."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import subprocess
import tarfile
import tempfile
import urllib.request

COMMIT = "447486c14b7af6ffb610c47d9b800703b4e628f4"
URL = f"https://codeload.github.com/love2d-community/love-api/tar.gz/{COMMIT}"
HERE = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--lua", default="lua", help="Lua 5.1 interpreter")
args = parser.parse_args()
archive = urllib.request.urlopen(URL).read()
with tempfile.TemporaryDirectory(prefix="ziran-love-reference-") as temp:
    directory = Path(temp)
    with tarfile.open(fileobj=io.BytesIO(archive), mode="r:gz") as tar:
        for member in tar.getmembers():
            parts = Path(member.name).parts[1:]
            if member.isfile() and parts and ".." not in parts and parts[-1].endswith(".lua"):
                target = directory.joinpath(*parts)
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(tar.extractfile(member).read())
    lines = subprocess.check_output([args.lua, str(HERE / "inventory.lua"), str(directory)], text=True).splitlines()
features = []
for line in lines:
    category, name, definition = line.split("\t")
    features.append({"id": name, "category": category, "name": name, "url": f"https://love2d.org/wiki/{definition}"})
assert len({f["id"] for f in features}) == len(features), "Duplicate API features"
inventory = {
    "$schema": "../inventory.schema.json", "suite": "love",
    "sources": [{"name": "LÖVE API reference", "version": f"11.5 / {COMMIT[:12]}", "url": URL,
                 "definitions": f"https://github.com/love2d-community/love-api/tree/{COMMIT}",
                 "sha256": hashlib.sha256(archive).hexdigest(), "license": "zlib"}],
    "features": sorted(features, key=lambda f: f["id"]), "excluded": []
}
(HERE / "inventory.json").write_text(json.dumps(inventory, ensure_ascii=False, indent=2) + "\n")
print(f"Pinned {len(features)} LÖVE API features")
