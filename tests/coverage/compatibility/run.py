"""Compare public entry points independently from behavioral conformance."""

import argparse
import json
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
MODULE = ROOT / "modules/react"
PLATFORMS = ("android", "android-ndk", "linux", "windows")


def exports(name):
    sources = json.loads((HERE / "exports.json").read_text())
    paths = {"react-dom": "dom.ts", "react-dom/client": "client.ts"}
    missing, exposed = [], []
    for entry in sources:
        package = entry["name"]
        if package.split("/")[0] != name:
            continue
        version = entry["version"]
        if package == "react-native":
            native = (MODULE / "native.c").read_text()
            implemented = set(re.findall(r'\bzxv_export\(\s*"(\w+)"', native))
            declarations = (MODULE / "native.d.ts").read_text()
            implemented &= set(
                re.findall(r"^export declare const (\w+)", declarations, re.M)
            )
        else:
            source = (MODULE / paths[package]).read_text()
            implemented = set(re.findall(r"^export const (\w+)", source, re.M))
        for symbol in entry["exports"]:
            bucket = exposed if symbol in implemented else missing
            bucket.append(f"{package}.{symbol}")
    return dict(
        name=name,
        version=version,
        total=len(exposed) + len(missing),
        exposed=exposed,
        missing=len(missing),
        absent=missing,
        verified=None,
    )


def read_ui(path):
    if not path:
        return {}
    report = json.loads(path.read_text())
    if report["format"] != 1 or not report["commit"] or not report["suites"]:
        raise ValueError("Expected a versioned UI report")
    return {
        suite["name"]: {**suite, "commit": report["commit"]}
        for suite in report["suites"]
    }


def measure(only, ui):
    for name in ("react-native", "react-dom"):
        if only in (None, name):
            yield exports(name)
    if only:
        return
    for name in ("react", "mui", "css"):
        inventory = json.loads((HERE.parent / name / "inventory.json").read_text())
        total = len(inventory["features"])
        verified = None
        if ui:
            suite = ui[name]
            expected = [f["id"] for f in inventory["features"]]
            if (
                suite["sources"] != inventory["sources"]
                or [f["id"] for f in suite["features"]] != expected
            ):
                raise ValueError(f"UI report does not match the {name} inventory")
            verified = sum(
                f["status"] == "pass" and bool(f["cases"]) for f in suite["features"]
            )
        yield dict(
            name=name,
            total=total,
            verified=verified,
            report_commit=ui[name]["commit"] if ui else None,
            missing=None if verified is None else total - verified,
        )
    for name in PLATFORMS:
        args = (
            [HERE.parent / "android/run.py"]
            if name == "android"
            else [HERE / "native.py", name]
        )
        report = json.loads(
            subprocess.check_output(["python3", *args, "--json"], cwd=ROOT)
        )
        yield {
            key: report[key]
            for key in ("name", "version", "total", "verified", "missing")
        }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("suite", nargs="?", choices=["react-native", "react-dom"])
    parser.add_argument(
        "--ui-report",
        type=Path,
        help="JSON output of coverage:ui with matching source inventories",
    )
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--require-complete", action="store_true")
    args = parser.parse_args()
    rows = list(measure(args.suite, read_ui(args.ui_report)))
    if args.json:
        print(json.dumps(rows, indent=2))
    else:
        if args.ui_report and not args.suite:
            print(
                "UI behavior report from SDK revision",
                next(r["report_commit"] for r in rows if r.get("report_commit")),
            )
        print("Suite                Inventory    Exposed    Missing   Verified")
        for row in rows:
            shown = len(row["exposed"]) if "exposed" in row else None
            counts = (row["total"], shown, row["missing"], row["verified"])
            print(
                f"{row['name']:<20}"
                + "".join(f"{n if n is not None else '-':>11}" for n in counts)
            )
            if args.suite:
                print("Missing exports:", ", ".join(row["absent"]))
        print(
            "Exposed counts names only. A dash means unmeasured. Run coverage:ui for behavior."
        )
    if args.require_complete and any(
        not r["total"] or r["verified"] != r["total"] or r["missing"] for r in rows
    ):
        raise SystemExit(1)


if __name__ == "__main__":
    main()
