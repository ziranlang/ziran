#!/usr/bin/env python3
"""Mixed GFM regression and separately reported independent reference differences."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

import formats

ROOT = formats.ROOT
CASES = ROOT / "tests/coverage/marked/format_cases.json"
REFERENCE = CASES.with_name("format_reference.json")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--markdown-backends", action="store_true")
    parser.add_argument("--reference", type=Path, help="Optional independent cmark-gfm 0.29.0.gfm.14 executable")
    args = parser.parse_args()
    rows = json.loads(CASES.read_text())["cases"]
    reference = json.loads(REFERENCE.read_text())
    if args.reference:
        for row in reference["cases"]:
            observed = subprocess.check_output([str(args.reference), *reference["reference"]["arguments"]], input=row["input"], text=True)
            if observed != row["expected"]:
                raise ValueError(f"Independent reference changed: {row['id']}")
    subprocess.run(["make", "-s", "-j1", "build/ziran-compile", "build/ziran-run"], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory(prefix="markdown-mixed-") as directory:
        scratch = Path(directory)
        tools = dict(compiler=ROOT / "build/ziran-compile", runner=ROOT / "build/ziran-run")
        spec = formats.execute("gfm", rows, scratch, tools, args.markdown_backends)
        independent = formats.execute("gfm", reference["cases"], scratch, tools)
        uniform = formats.fixtures("gfm")
        for row in uniform:
            row["options"] = {"gfm": True}
        uniform_results = formats.execute("gfm", uniform, scratch, tools)
    document = dict(
        source_sha256={str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in (CASES, REFERENCE)},
        spec_mixed=spec,
        cmark_exact_differential=dict(reference=reference["reference"], results=independent),
        uniform_default_gfm=dict(protocol="All extensions enabled against every published HTML column; base example protocol differences retained", results=uniform_results))
    args.output.write_text(json.dumps(document, indent=2) + "\n")
    for label, result in (("Reviewed spec mixed", spec), ("Independent cmark exact differential", independent), ("Uniform default GFM vs published HTML columns", uniform_results)):
        print(label, sum(row["status"] == "pass" for row in result), "/", len(result))
    if any(row["status"] != "pass" for row in spec):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
