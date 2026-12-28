"""Generate the GUI benchmarks data for the benchmarks page.

Reads every committed suite snapshot ``tests/benchmarks/suites/gui-*.json`` — one
per measured run, plus the selected full sweep below. The runner in
``tests/benchmarks/gui/run.py`` provides measurements for the
applications under the native current and baseline toolchains plus the web
build, with every failed step and its reason kept verbatim.

Run snapshots must carry the run.py report schema (``schema`` 1 with
``measured``, ``builds`` and ``apps``); anything else in the glob is skipped
so receipts and scratch files never reach the site.
"""

import glob
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SUITES = os.path.join(ROOT, "tests", "benchmarks", "suites")
CATALOG = os.path.join(ROOT, "tests", "benchmarks", "gui", "apps.json")
OUT = os.path.join(ROOT, "site", "assets", "gui-benchmarks.json")

CURRENT = os.path.join(SUITES, "omega-20261226", "gui.json")

DESCRIPTIONS = {
    "mui": "Material UI with buttons, form controls and a scrolling component gallery.",
    "counter": (
        "The examples/counter starter: one button and a label, the smallest "
        "UI program in the checkout."
    ),
    "account-forms": (
        "The Account forms cookbook example: screen navigation, sign-in and "
        "account forms with two validated text fields."
    ),
    "diary": (
        "Diary: a journal app with a scrollable entry list backed by entity "
        "storage and a text editor."
    ),
    "practice": (
        "Practice: Tai Chi lesson cards leading into an animated lesson scene."
    ),
    "breeze": (
        "Inner Breeze: the breathing exercise app, an animated session ring "
        "and timing on its start screen."
    ),
}


def native_stat(entry):
    """The aggregate numbers the page shows, with local paths dropped."""
    if not entry:
        return None
    keys = (
        "sessions",
        "cold_start_ms",
        "click_latency_ms",
        "typing_latency_ms",
        "scroll_latency_ms",
        "frames",
        "cpu_ms_per_frame",
        "peak_rss_kib",
        "peak_rss_max_kib",
        "image_bytes",
        "image_sha256",
    )
    out = {key: entry[key] for key in keys if key in entry}
    for phase in ("scroll", "typing", "animation", "start-idle"):
        key = f"{phase}_frames"
        if key in entry:
            out[key] = entry[key]
    return out


def web_stat(entry):
    if not entry:
        return None
    keys = (
        "visits",
        "cold_start_fcp_ms",
        "cold_start_first_frame_ms",
        "frames",
        "click_latency_ms",
        "typing_latency_ms",
        "scroll_latency_ms",
        "cpu_ms_per_frame",
        "peak_rss_kib",
        "image_bytes",
        "failed_visits",
        "errors",
    )
    return {key: entry[key] for key in keys if key in entry}


def failures_of(run, app_id, app_entry):
    merged = [
        {"app": app_id, **failure}
        for failure in run.get("failures", [])
        if failure.get("app") == app_id
    ]
    merged.extend(app_entry.get("failures", []))
    return merged


def distill_run(path):
    with open(path) as stream:
        raw = json.load(stream)
    if raw.get("schema") != 1 or "builds" not in raw or "apps" not in raw:
        return None
    apps = {}
    for app_id, entry in raw["apps"].items():
        apps[app_id] = {
            "native": {
                "current": native_stat(entry["native"].get("current")),
                "baseline": native_stat(entry["native"].get("baseline")),
            },
            "web": web_stat(entry.get("web")),
            "failures": failures_of(raw, app_id, entry),
        }
    failed = sorted(app_id for app_id, app in apps.items() if app["failures"])
    summary = (
        "failed steps in " + ", ".join(failed)
        if failed
        else "all sessions and web visits passed"
    )
    hosts = {}
    for variant, host in raw.get("hosts", {}).items():
        if host.get("sha256"):
            hosts[variant] = {"sha256": host["sha256"]}
    return {
        "id": os.path.splitext(os.path.basename(path))[0],
        "measured": raw.get("measured"),
        "commit": raw.get("current", {}).get("commit"),
        "baseline_commit": raw.get("baseline", {}).get("commit"),
        "measured_cpu": raw.get("measured_cpu"),
        "machine": {
            "model": raw.get("machine", {}).get("model"),
            "kernel": raw.get("machine", {}).get("kernel"),
        },
        "hosts": hosts,
        "summary": summary,
        "apps": apps,
        "failures": raw.get("failures", []),
    }


def main():
    catalog = json.load(open(CATALOG))
    metas = [
        {
            "id": app["id"],
            "title": "Counter" if app["id"] == "counter" else app["title"],
            "description": DESCRIPTIONS.get(app["id"], ""),
            "window": app.get("window"),
        }
        for app in catalog["apps"]
    ]
    runs = []
    for path in sorted(glob.glob(os.path.join(SUITES, "gui-*.json"))):
        try:
            run = distill_run(path)
        except (OSError, ValueError, KeyError) as error:
            print(f"skip {path}: {error}", file=sys.stderr)
            continue
        if run is None:
            print(f"skip {path}: not a run.py report", file=sys.stderr)
            continue
        runs.append(run)
    current = distill_run(CURRENT)
    if not current or set(current["apps"]) != {meta["id"] for meta in metas}:
        raise ValueError("Expected a complete GUI sweep for the current catalog")
    current["id"] = os.path.basename(os.path.dirname(CURRENT))
    runs.append(current)
    runs.sort(key=lambda run: (run["measured"] or "", run["id"]))
    out = {
        "schema": 1,
        "generated": current["measured"],
        "apps": metas,
        "runs": runs,
    }
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w") as handle:
        json.dump(out, handle, indent=1)
        handle.write("\n")
    print(f"{len(runs)} run(s) from {SUITES} -> {OUT}")
    for run in runs:
        print(f"  {run['id']}: {run['measured']} commit {run['commit']} — {run['summary']}")


if __name__ == "__main__":
    main()
