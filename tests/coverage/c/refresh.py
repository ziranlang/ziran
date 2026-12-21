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
    # Annex B lists each precision variant and function-like macro separately.
    # A passing clause example must never imply that every variant ran.
    summary = re.search(r"^\s*Annex B\s*$([\s\S]*?)^\s*Annex C\s*$", text[end:], re.M)
    page = text[:end + summary.start(1)].count("\f") + 1
    header = None
    declarations = {}
    for line in summary[1].splitlines(keepends=True):
        page += line.count("\f")
        if match := re.match(r"^\s*B\.\d+ .*<([a-z0-9]+\.h)>", line):
            header = match[1]
            continue
        if not header:
            continue
        # Include signal's function pointer return, offsetof, and type-generic
        # macros, which are printed as a table of names without signatures.
        names = re.findall(r"\b(\w+)\(", line)
        # The annex also lists object macros, typedefs, streams, struct tags
        # and alternative spellings in columns above the function prototypes.
        table = line.strip().replace('_ _bool', '__bool').replace('struct ', '')
        if header == 'stdint.h':
            table = table.replace('(value)', '')
        if re.fullmatch(r'[a-zA-Z_][a-zA-Z0-9_ ]*', table):
            names = table.split()
        if table.startswith('#pragma STDC '):
            names = [table.split()[2]]
        if header in ('stdint.h', 'inttypes.h'):
            names = [variant for name in names for variant in (
                [re.sub(r'(?<!MI)N(?=_|$)', width, name) for width in ('8', '16', '32', '64')]
                if re.search(r'(?<!MI)N(?=_|$)', name) else [name])]
        for name in names:
            key = f"api/{header}/{name}"
            declarations[key] = dict(id=key, name=name, category=header, url=f"{URL}#page={page}")
    if not {'api/math.h/sinf', 'api/stdio.h/printf', 'api/string.h/memcpy', 'api/limits.h/INT_MAX', 'api/stdint.h/uint32_t'} <= declarations.keys():
        raise ValueError('Incomplete Annex B declarations')
    features.extend(declarations.values())
    inventory = {
        "$schema": "../inventory.schema.json",
        "suite": "c",
        "sources": [{
            "name": "WG14 C99 consolidated draft with Technical Corrigenda 1–3",
            "version": "C99 TC3 / N1256",
            "url": URL,
            "sha256": hashlib.sha256(document).hexdigest(),
            "license": "ISO/IEC draft; section identifiers, titles and declaration names",
        }],
        "features": features,
        "excluded": [],
    }
    target = Path(__file__).with_name("inventory.json")
    target.write_text(json.dumps(inventory, indent=2, ensure_ascii=False) + "\n")
    print(f"C99: {len(features)} sections and library declarations")


if __name__ == "__main__":
    main()
