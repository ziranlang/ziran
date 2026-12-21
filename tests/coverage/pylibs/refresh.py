#!/usr/bin/env python3
"""Generate pinned public API inventories for Ziran's C99 Python-compatible modules."""

import hashlib
import importlib
import inspect
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
COVERAGE = ROOT / "tests/coverage"
PINNED = {"python": "3.13.5", "numpy": "2.2.4", "requests": "2.32.3"}

SUITES = {
    "re": {
        "modules": ["re"],
        "classes": ["Pattern", "Match"],
        "doc": "https://docs.python.org/3.13/library/re.html",
        "license": "Python Software Foundation License Version 2",
    },
    "pathlib": {
        "modules": ["pathlib", "posixpath"],
        "classes": ["Path", "PurePosixPath"],
        "doc": "https://docs.python.org/3.13/library/pathlib.html",
        "license": "Python Software Foundation License Version 2",
    },
    "collections": {
        "modules": ["collections", "heapq", "bisect"],
        "classes": ["deque", "Counter", "defaultdict", "OrderedDict"],
        "doc": "https://docs.python.org/3.13/library/collections.html",
        "license": "Python Software Foundation License Version 2",
    },
    "datetime": {
        "modules": ["datetime"],
        "classes": ["date", "time", "datetime", "timedelta", "timezone"],
        "doc": "https://docs.python.org/3.13/library/datetime.html",
        "license": "Python Software Foundation License Version 2",
    },
    "struct": {
        "modules": ["struct", "base64"],
        "classes": ["Struct"],
        "doc": "https://docs.python.org/3.13/library/struct.html",
        "license": "Python Software Foundation License Version 2",
    },
    "random": {
        "modules": ["random", "statistics"],
        "classes": ["Random"],
        "doc": "https://docs.python.org/3.13/library/random.html",
        "license": "Python Software Foundation License Version 2",
    },
    "requests": {
        "modules": ["requests", "urllib.parse"],
        "classes": ["Request", "PreparedRequest", "Response", "Session"],
        "doc": "https://requests.readthedocs.io/en/latest/api/",
        "license": "Apache-2.0",
        "licenses": {"urllib.parse": "Python Software Foundation License Version 2"},
    },
    "numpy": {
        "modules": ["numpy", "numpy.linalg"],
        "classes": ["ndarray"],
        "doc": "https://numpy.org/doc/2.2/reference/index.html",
        "license": "BSD-3-Clause",
    },
    "itertools": {
        "modules": ["itertools", "functools"],
        "classes": [],
        "doc": "https://docs.python.org/3.13/library/itertools.html",
        "license": "Python Software Foundation License Version 2",
    },
    "argparse": {
        "modules": ["argparse"],
        "classes": ["ArgumentParser", "Namespace"],
        "doc": "https://docs.python.org/3.13/library/argparse.html",
        "license": "Python Software Foundation License Version 2",
    },
    "tkinter": {
        "modules": ["tkinter", "tkinter.ttk", "tkinter.messagebox"],
        "classes": [
            "Tk",
            "Frame",
            "Label",
            "Button",
            "Entry",
            "Text",
            "Canvas",
            "Checkbutton",
            "Radiobutton",
            "Listbox",
            "Scale",
            "Menu",
            "StringVar",
            "IntVar",
        ],
        "doc": "https://docs.python.org/3.13/library/tkinter.html",
        "license": "Python Software Foundation License Version 2",
    },
}


def source_info(mod_name: str, spec: dict) -> dict:
    mod = importlib.import_module(mod_name)
    try:
        fpath = inspect.getsourcefile(mod) or getattr(mod, "__file__", None)
    except TypeError:
        fpath = getattr(mod, "__file__", None)
    if fpath and Path(fpath).is_file():
        digest = hashlib.sha256(Path(fpath).read_bytes()).hexdigest()
    else:
        # Built-in C module (e.g., itertools): hash its deterministic public surface.
        names = "\n".join(sorted(n for n in dir(mod) if not n.startswith("_")))
        digest = hashlib.sha256(names.encode()).hexdigest()
    package = mod_name.split(".")[0]
    if package in {"numpy", "requests"}:
        version = importlib.import_module(package).__version__
        if version != PINNED[package]:
            raise ValueError(f"Expected {package} {PINNED[package]}, got {version}")
    else:
        version = "CPython " + PINNED["python"]
    if package == "requests":
        url = f"https://pypi.org/project/requests/{version}/"
    elif package == "numpy":
        url = f"https://pypi.org/project/numpy/{version}/"
    else:
        url = f"https://docs.python.org/3.13/library/{mod_name}.html"
    return {
        "name": f"{mod_name} ({version})",
        "version": str(version),
        "url": url,
        "sha256": digest,
        "license": spec.get("licenses", {}).get(mod_name, spec["license"]),
    }


def collect_features(suite_name: str, spec: dict) -> list[dict]:
    features = {}
    doc = spec["doc"]

    def add(fid: str, category: str):
        if fid not in features:
            features[fid] = {"id": fid, "name": fid, "category": category, "url": doc}

    for idx, mod_name in enumerate(spec["modules"]):
        mod = importlib.import_module(mod_name)
        exports = getattr(mod, "__all__", None)
        if exports is None:
            exports = [n for n in dir(mod) if not n.startswith("_")]
        prefix = "" if idx == 0 else f"{mod_name}."
        cat = mod_name
        for name in sorted(set(exports)):
            if name.startswith("_"):
                continue
            add(f"{prefix}{name}", cat)
        classes = {n for n in exports if not n.startswith("_") and inspect.isclass(getattr(mod, n, None))}
        if idx == 0:
            classes.update(spec["classes"])
        for cls_name in sorted(classes):
            cls = getattr(mod, cls_name, None)
            if cls is None:
                continue
            for member in sorted(dir(cls)):
                if member.startswith("_"):
                    continue
                add(f"{prefix}{cls_name}.{member}", prefix + cls_name)

    return list(features.values())


def main():
    if sys.implementation.name != "cpython" or sys.version.split()[0] != PINNED["python"]:
        raise ValueError(f"Expected CPython {PINNED['python']}, got {sys.version}")
    for name, spec in SUITES.items():
        sources = [source_info(m, spec) for m in spec["modules"]]
        features = collect_features(name, spec)
        out_dir = COVERAGE / name
        out_dir.mkdir(parents=True, exist_ok=True)
        payload = {
            "$schema": "../inventory.schema.json",
            "suite": name,
            "sources": sources,
            "features": features,
            "excluded": [],
        }
        (out_dir / "inventory.json").write_text(json.dumps(payload, indent=2) + "\n")
        print(f"{name}: {len(features)} features")


if __name__ == "__main__":
    main()
