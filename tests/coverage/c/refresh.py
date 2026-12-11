#!/usr/bin/env python3
"""Refresh the C99 section inventory from the WG14 consolidated draft."""

import hashlib
import json
from pathlib import Path
import re
import subprocess
import tempfile
from urllib.request import urlopen


URL = "https://www.open-std.org/jtc1/sc22/wg14/www/docs/n1256.pdf"


def main():
    document = urlopen(URL, timeout=60).read()
    with tempfile.TemporaryDirectory(prefix="ziran-c99-reference-") as directory:
        pdf = Path(directory) / "n1256.pdf"
        pdf.write_bytes(document)
        text = subprocess.check_output(["pdftotext", "-layout", str(pdf), "-"]).decode()

    # Skip the contents and stop before the annexes/index. The body includes
    # individual library-function sections omitted by the printed contents.
    start = re.search(r"^\s*5\.1\s+Conceptual models\s*$", text, re.M).start()
    end = re.search(r"^\s*Annex A\s*$", text[start:], re.M).start() + start
    sections = {}
    page = text[:start].count("\f") + 1
    for line in text[start:end].splitlines(keepends=True):
        page += line.count("\f")
        match = re.match(r"^\s*([567](?:\.\d+)+)\s+([A-Z].*?)\s*$", line)
        if match:
            number, title = match.groups()
            if re.search(r"\.\s+\.", title):
                continue
            if number in sections:
                raise ValueError(f"Repeated C99 section {number}")
            sections[number] = (title, page)

    features = []
    for number, (title, page) in sections.items():
        if any(other.startswith(number + ".") for other in sections):
            continue
        features.append({
            "id": f"section/{number}",
            "category": {"5": "environment", "6": "language", "7": "library"}[number[0]],
            "name": f"{number} {title}",
            "url": f"{URL}#page={page}",
        })
    if len(features) < 400 or "section/7.24.6.3.2" not in {f["id"] for f in features}:
        raise ValueError("Incomplete C99 reference extraction")
    inventory = {
        "$schema": "../inventory.schema.json",
        "suite": "c",
        "sources": [{
            "name": "WG14 C99 consolidated draft with Technical Corrigenda 1–3",
            "version": "C99 TC3 / N1256",
            "url": URL,
            "sha256": hashlib.sha256(document).hexdigest(),
            "license": "ISO/IEC draft; section identifiers and titles only",
        }],
        "features": features,
        "excluded": [],
    }
    target = Path(__file__).with_name("inventory.json")
    target.write_text(json.dumps(inventory, indent=2, ensure_ascii=False) + "\n")
    print(f"C99: {len(features)} leaf sections from clauses 5, 6 and 7")


if __name__ == "__main__":
    main()
