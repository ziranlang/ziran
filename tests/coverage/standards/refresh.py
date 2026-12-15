#!/usr/bin/env python3
"""Inventory named grammar productions from pinned public specifications."""

import argparse
import hashlib
import json
import re
import urllib.request
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SOURCES = {
    "json": {
        "name": "JSON grammar",
        "version": "RFC 8259 / STD 90",
        "url": "https://www.rfc-editor.org/rfc/rfc8259.txt",
        "sha256": "61a5378f4255c720beb2a4b4a63b29540147c140f36988bf086291989b4cd2d7",
        "license": "IETF Trust Legal Provisions",
    },
    "xml": {
        "name": "XML grammar",
        "version": "XML 1.0, Fifth Edition (26 November 2008)",
        "url": "https://www.w3.org/TR/2008/REC-xml-20081126/",
        "sha256": "f58a4b9e1e5b8bac13fb55c4e5c7c8c5e2c176aa45ee68e2f1ab2498511927ec",
        "license": "W3C Document License",
    },
}


class Productions(HTMLParser):
    def __init__(self):
        super().__init__()
        self.tables = []
        self.text = None
        self.anchors = []
        self.rows = []

    def handle_starttag(self, tag, attributes):
        attributes = dict(attributes)
        if tag == "table":
            self.tables.append("scrap" in attributes.get("class", "").split())
        if tag == "tr" and any(self.tables):
            self.text = []
            self.anchors = []
        if tag == "a" and self.text is not None:
            self.anchors.append(attributes.get("name", attributes.get("id", "")))

    def handle_endtag(self, tag):
        if tag == "tr" and self.text is not None:
            self.rows.append((" ".join("".join(self.text).split()), self.anchors))
            self.text = None
        if tag == "table":
            self.tables.pop()

    def handle_data(self, data):
        if self.text is not None:
            self.text.append(data)


def inventory(suite, data):
    source = SOURCES[suite]
    actual = hashlib.sha256(data).hexdigest()
    if actual != source["sha256"]:
        raise ValueError(f"{suite} specification changed: expected {source['sha256']}, got {actual}")
    features = []
    if suite == "json":
        section = "2"
        for line in data.decode().splitlines():
            heading = re.match(r"^([2-7])\. +", line)
            if heading:
                section = heading[1]
            rule = re.match(r"^ +([A-Za-z][A-Za-z0-9-]*) +=", line)
            if rule:
                features.append({
                    "id": rule[1],
                    "category": "RFC 8259 grammar",
                    "name": rule[1],
                    "url": f"https://www.rfc-editor.org/rfc/rfc8259.html#section-{section}",
                })
        expected = 30
    else:
        parser = Productions()
        parser.feed(data.decode())
        for text, anchors in parser.rows:
            rule = re.match(r"^\[(\d+[a-z]?)\]\s+([A-Za-z][A-Za-z0-9]*)\s+::=", text)
            if rule:
                anchor = "NT-" + rule[2]
                if anchor not in anchors:
                    raise ValueError(f"Missing production anchor: {anchor}")
                features.append({
                    "id": anchor,
                    "category": "Compatibility productions" if int(re.match(r"\d+", rule[1])[0]) >= 84 else "XML 1.0 grammar",
                    "name": f"[{rule[1]}] {rule[2]}",
                    "url": source["url"] + "#" + anchor,
                })
        expected = 85
    ids = [row["id"] for row in features]
    if len(ids) != expected or len(set(ids)) != expected:
        raise ValueError(f"Unexpected {suite} grammar inventory: {len(ids)} rules")
    return {
        "$schema": "../inventory.schema.json",
        "suite": suite,
        "sources": [source],
        "features": features,
        "excluded": [],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("suite", choices=SOURCES)
    parser.add_argument("--source", type=Path, help="Read an exact pinned specification copy")
    options = parser.parse_args()
    if options.source:
        data = options.source.read_bytes()
    else:
        with urllib.request.urlopen(SOURCES[options.suite]["url"], timeout=30) as response:
            data = response.read()
    result = inventory(options.suite, data)
    destination = ROOT / "tests/coverage" / options.suite / "inventory.json"
    destination.parent.mkdir(exist_ok=True)
    destination.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n")
    print(f"{options.suite}: {len(result['features'])} independently inventoried grammar productions")


if __name__ == "__main__":
    main()
