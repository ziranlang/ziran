#!/usr/bin/env python3
"""Pin the complete LÖVE 11.5 API inventory (functions, callbacks, methods, enums)."""
import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import urllib.request

COMMIT = "447486c14b7af6ffb610c47d9b800703b4e628f4"
URL = f"https://codeload.github.com/love2d-community/love-api/tar.gz/{COMMIT}"
RUNTIME_COMMIT = "6eb8d546736d5915a8b5af30b2cf33456dfdcb1a"
KEYBOARD_URL = f"https://raw.githubusercontent.com/love2d/love/{RUNTIME_COMMIT}/src/modules/keyboard/Keyboard.cpp"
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
keyboard = urllib.request.urlopen(KEYBOARD_URL).read()
excluded = []
for enum, section in [("KeyConstant", "keyEntries"), ("Scancode", "scancodeEntries")]:
    # The community glossary mixes old SDL 1 key names with an incomplete SDL 2
    # list. The released runtime's public string maps define the 11.5 vocabulary.
    block = keyboard.decode().split(f"Keyboard::{section}[] =", 1)[1].split("\n};", 1)[0]
    constants = [json.loads('"' + value + '"') for value in
                 re.findall(r'^\s*\{"((?:\\.|[^"\\])*)",', block, re.MULTILINE)]
    assert constants and len(constants) == len(set(constants)), f"Invalid {enum} vocabulary"
    prefix = enum + "/"
    previous = [f for f in features if f["id"].startswith(prefix)]
    for feature in previous:
        if feature["id"][len(prefix):] not in constants:
            excluded.append({**feature, "reason": f"Not accepted by the official LÖVE 11.5 {enum} string map at {RUNTIME_COMMIT}; obsolete community glossary entry."})
    features = [f for f in features if not f["id"].startswith(prefix)]
    features.extend({"id": prefix + value, "category": "keyboard enums", "name": prefix + value,
                     "url": f"https://love2d.org/wiki/{enum}"} for value in constants)
inventory = {
    "$schema": "../inventory.schema.json", "suite": "love",
    "sources": [{"name": "LÖVE API reference", "version": f"11.5 / {COMMIT[:12]}", "url": URL,
                 "definitions": f"https://github.com/love2d-community/love-api/tree/{COMMIT}",
                 "sha256": hashlib.sha256(archive).hexdigest(), "license": "zlib"},
                {"name": "Official LÖVE keyboard constants", "version": f"11.5 / {RUNTIME_COMMIT[:12]}",
                 "url": KEYBOARD_URL, "sha256": hashlib.sha256(keyboard).hexdigest(), "license": "zlib"}],
    "features": sorted(features, key=lambda f: f["id"]), "excluded": sorted(excluded, key=lambda f: f["id"])
}
(HERE / "inventory.json").write_text(json.dumps(inventory, ensure_ascii=False, indent=2) + "\n")
print(f"Pinned {len(features)} LÖVE API features")
