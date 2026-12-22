#!/usr/bin/env python3
"""The report on the package index names every pin that is not published."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import cohort  # noqa: E402

pins = {"z/a": "1" * 40, "z/b": "2" * 40, "z/c": "3" * 40}
row = {name: {"commit": commit, "build": "f" * 40} for name, commit in pins.items()}
assert cohort.publication_report(pins, row, str) == (
    True, "PASS the package index has all 3 packages at the SDK pins")
old = {**row, "z/b": {"commit": "9" * 40, "build": "f" * 40}}
del old["z/c"]
passed, line = cohort.publication_report(pins, old, lambda commit: "noon")
assert not passed and line == ("2 of 3 packages are not published at the SDK pins "
                               "(last publication: SDK fffffffff, noon): z/b, z/c"), line
passed, line = cohort.publication_report(pins, {}, str)
assert not passed and "SDK none, never" in line, line
print("PASS the package index report names unpublished pins")
