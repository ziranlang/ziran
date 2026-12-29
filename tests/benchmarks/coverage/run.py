"""Fresh-process Linux comparisons of executable coverage fixtures with their oracles."""

import argparse
import hashlib
import json
import os
import platform
import subprocess
import sys
import tempfile
import time
from collections import defaultdict
from contextlib import nullcontext
from datetime import UTC, datetime
from decimal import Decimal
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DATES = ROOT / "tests/coverage/dates"
COMPILER = ROOT / "build/ziran-compile"
RUNNER = ROOT / "build/ziran-run"
sys.path.insert(0, str(DATES))


def digest(data):
    return hashlib.sha256(data).hexdigest()


def execute(cmd, cwd=ROOT, env=None, data=None):
    result = subprocess.run(
        cmd, check=False, cwd=cwd, env=env, input=data, capture_output=True, timeout=300
    )
    if result.returncode:
        raise ValueError(
            f"{Path(cmd[0]).name} exited {result.returncode}: "
            + (result.stderr or result.stdout)[-480:].decode(errors="replace")
        )
    return result.stdout


def sample(peak, cmd, cwd, env, data, expected):
    start = time.perf_counter_ns()
    raw = execute([peak, *cmd], cwd, env, data)
    elapsed = (time.perf_counter_ns() - start) / 1e6
    if not raw.startswith(expected + b"{"):
        raise ValueError("output changed during measurement")
    memory = json.loads(raw[len(expected) :])["peak_rss_kib"]
    if memory <= 0:
        raise ValueError("missing peak RSS")
    return round(elapsed, 4), memory


def json_lines(data):
    # Keep booleans distinct from numbers while accepting 1 and 1.0 as equal.
    def number(text):
        return ("number", Decimal(text))

    return [json.loads(line, parse_int=number, parse_float=number) for line in data.splitlines()]


class Comparison:
    def __init__(self, work, runs):
        self.work = work
        self.runs = runs
        self.rows = []
        self.peak = work / "peak"
        execute([ROOT / "tests/standalone-cc", "-O2", HERE.parent / "modules/peak.c", "-o", self.peak])

    def case(
        self,
        group,
        name,
        source,
        ref,
        *,
        zone="UTC",
        cwd=ROOT,
        ref_cwd=None,
        data=None,
        env=None,
        ref_data=None,
        header=b"",
        json_count=None,
        isolated=False,
    ):
        row = {
            "group": group,
            "name": name,
            "zone": zone,
            "source_sha256": digest(source.read_bytes()),
        }
        self.rows.append(row)
        if len(self.rows) % 50 == 0:
            print("Comparison", len(self.rows), group, name, flush=True)
        env = dict(env or os.environ, TZ=zone)
        image = self.work / "case.zx"
        image.unlink(missing_ok=True)
        try:
            start = time.perf_counter_ns()
            execute([COMPILER, "build", source, "--target", "zx", "-o", image], cwd, env)
            row["compile_ms"] = round((time.perf_counter_ns() - start) / 1e6, 4)
            row["image_bytes"] = image.stat().st_size
            commands = {
                "original": (ref, ref_cwd or cwd, env, ref_data if ref_data is not None else data),
                "zx": ([RUNNER, image], cwd, env, data),
            }

            def observe(key, verified=None):
                cmd, directory, environment, stdin = commands[key]
                # The pathlib and argparse clients write real files. Give
                # every invocation a clean directory outside the timed interval.
                workspace = (
                    tempfile.TemporaryDirectory(dir=self.work)
                    if isolated else nullcontext(directory)
                )
                with workspace as current:
                    if verified is None:
                        return execute(cmd, current, environment, stdin)
                    return sample(self.peak, cmd, current, environment, stdin, verified)

            expected, actual = (observe(key) for key in commands)
            if not expected.startswith(header):
                raise ValueError("Unexpected oracle version header")
            expected = expected[len(header) :]
            matches = expected == actual
            if json_count is not None:
                lines = json_lines(expected)
                matches = len(lines) == json_count and lines == json_lines(actual)
                row["zx_stdout_sha256"] = digest(actual)
            if not expected.strip() or not matches:
                offset = next(
                    (i for i, (a, b) in enumerate(zip(expected, actual)) if a != b),
                    min(len(expected), len(actual)),
                )
                raise ValueError(
                    f"output differs at {offset}: {expected[offset : offset + 80]!r} vs {actual[offset : offset + 80]!r}"
                )
            row.update(lines=len(expected.splitlines()), stdout_sha256=digest(expected))
            values = defaultdict(list)
            order = list(commands)
            for _ in range(self.runs):
                for key in order:
                    values[key].append(
                        observe(key, header + expected if key == "original" else actual)
                    )
                order.reverse()
            for key, observations in values.items():
                times, peaks = zip(*observations)
                row[key] = {
                    "samples_ms": times,
                    "median_ms": median(times),
                    "peak_rss_kib": max(peaks),
                }
            row["zx_over_original"] = round(
                row["zx"]["median_ms"] / row["original"]["median_ms"], 5
            )
        except (ValueError, subprocess.TimeoutExpired) as error:
            row["error"] = str(error).replace(str(self.work), "$TMP")
            print(group, name, zone, row["error"][:160], flush=True)


def python_cases(bench, refs, groups):
    import python_dates
    import python_libraries

    if platform.python_implementation() != "CPython" or platform.python_version() != "3.13.5":
        raise ValueError("Requires CPython 3.13.5")
    if "stdlib" in groups:
        for name in python_dates.CASES:
            source = DATES / (name + ".py")
            if not source.exists():
                source = DATES.parent / "python/programs" / source.name
            bench.case("stdlib", name, source, [sys.executable, "-I", source])
    if "libraries" in groups:
        env = dict(os.environ, PYTHONPATH=str(refs))
        pins = dict(python_libraries.VERSIONS, **{"time-machine": "3.6.0"})
        versions = json.loads(
            execute(
                [
                    sys.executable,
                    "-c",
                    'import importlib.metadata as m,json,sys;print(json.dumps({p:m.version(p).split("+")[0] for p in sys.argv[1:]}))',
                    *pins,
                ],
                env=env,
            )
        )
        if versions != pins:
            raise ValueError(f"Expected {pins}, found {versions}")
        names = set(python_libraries.CASES)
        for package in ("dateutil", "pendulum"):
            names.update(p.stem for p in DATES.glob(f"python_libraries_{package}*.txt"))
        for name in sorted(names):
            source = DATES / (name + ".py")
            bench.case("libraries", name, source, [sys.executable, source], env=env)
        return versions


DATE_GROUPS = [
    "datetime",
    "stdlib",
    "libraries",
    "zones",
    "packages",
    "lua",
    "typescript",
    "recurrence",
    "conversions",
]


def additional(bench, refs, groups, versions):
    for group in ("datetime", "itertools", "pathlib", "collections", "argparse"):
        if group not in groups:
            continue
        folder = bench.work / group
        folder.mkdir()
        fixtures = json.loads(
            execute(
                ["node", "--experimental-strip-types", HERE / "fixtures.ts", group, folder]
            )
        )
        for name in ("probe.py", "probe.ts", "probe.js", "probe.lua", "probe.c", "Main.java"):
            bench.case(
                group,
                name,
                folder / name,
                [sys.executable, folder / "probe.py"],
                json_count=fixtures["count"],
                isolated=group in {"pathlib", "argparse"},
            )
    if "conversions" in groups:
        from conversions import conversions

        conversions(bench, execute, versions)
    if "zones" in groups:
        import zone_sweep

        source = bench.work / "sweep.py"
        for start, count, program in zone_sweep.programs():
            source.write_text(program)
            bench.case(
                "zones",
                f"zones-{start + 1}-{start + count}",
                source,
                [sys.executable, "-I", source],
            )
    if "packages" in groups:
        import js_libraries as js

        inventory = json.loads(execute(["node", DATES / "js_libraries_inventory.cjs"], refs))
        if {key: v["version"] for key, v in inventory.items()} != js.PINS:
            raise ValueError(f"Requires {js.PINS}")
        versions.update(js.PINS, node=execute(["node", "--version"]).decode().strip())
        folder = bench.work / "packages"
        folder.mkdir()
        js.project(folder)
        for probe in js.probe_names():
            original, typed = js.sources(probe)
            for suffix, contents in [("js", original), ("ts", typed)]:
                source = folder / ("main." + suffix)
                source.write_text(contents)
                for zone in ["UTC", "America/New_York"]:
                    bench.case(
                        "packages-" + suffix,
                        probe,
                        source,
                        ["node", "--input-type=module"],
                        zone=zone,
                        cwd=folder,
                        ref_cwd=refs,
                        ref_data=original.encode(),
                    )
                source.unlink()
    for group in ("lua", "typescript"):
        if group not in groups:
            continue
        folder = bench.work / group
        if group == "lua":
            folder.mkdir()
        fixtures = json.loads(
            execute(["node", "--experimental-strip-types", HERE / "fixtures.ts", group, folder])
        )
        versions[group + "_runtime"] = fixtures["version"]
        env = dict(os.environ)
        if group == "typescript":
            env.pop("LC_ALL", None)
            env["LANG"] = "en_US.UTF-8"
            versions["typescript"] = json.loads(
                (ROOT / "node_modules/typescript-reference/package.json").read_text()
            )["version"]
        print(group, len(fixtures["ids"]), "programs", flush=True)
        for name in fixtures["ids"]:
            source = folder / (name + (".lua" if group == "lua" else ".ts"))
            ref = (
                [fixtures["engine"], source]
                if group == "lua"
                else [fixtures["engine"], folder / "run.js", name]
            )
            bench.case(group, name, source, ref, env=env)
    if "recurrence" in groups:
        from importlib.metadata import version

        import recurrences

        versions["python-dateutil"] = version("python-dateutil").split("+")[0]
        if versions["python-dateutil"] != "2.9.0":
            raise ValueError("Expected python-dateutil 2.9.0")
        source = bench.work / "recurrence.ts"
        lines = [
            'import {expandRRule} from "' + str(ROOT / "modules/time/recurrence.c") + '";',
            'import {print} from "ziran";',
        ]
        for _, start, rule in recurrences.CASES:
            lines.append(f'print(expandRRule("{start}", "{rule}", 12)!.join(","));')
        source.write_text("\n".join(lines))
        code = (
            "from recurrences import CASES, reference\n"
            "for _, start, rule in CASES: print(reference(start, rule, 12))"
        )
        bench.case(
            "recurrence", "bounded", source, [sys.executable, "-B", "-c", code], ref_cwd=DATES
        )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("refs", type=Path)
    parser.add_argument("--runs", type=int, default=4)
    parser.add_argument("--groups", nargs="+", choices=[*DATE_GROUPS, "itertools", "pathlib", "collections", "argparse"], default=DATE_GROUPS)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    if args.runs < 2:
        parser.error("Use at least two alternating rounds")
    os.environ.update(
        ZIRAN_ROOT=str(ROOT),
        LC_ALL="C",
        TZ="UTC",
        PYTHONHASHSEED="0",
        HARMONY_DESKTOP_RECOVERY="0",
        OPENBLAS_NUM_THREADS="1",
        OMP_NUM_THREADS="1",
    )
    for key in list(os.environ):
        if key in ("DISPLAY", "XAUTHORITY", "WAYLAND_DISPLAY", "DBUS_SESSION_BUS_ADDRESS") or (
            key.startswith("ZIRAN_") and ("PROFILE" in key or "ZX01_" in key)
        ):
            del os.environ[key]
    execute(["make", "-s", "-j1", "build/ziran-compile", "build/ziran-run", "build/zx-modules.so"])
    versions = {
        "python": platform.python_version(),
        "tzdata": Path("/usr/share/zoneinfo/tzdata.zi").read_text().splitlines()[0].split()[-1],
    }
    pins = {
        repo: execute(["git", "-C", repo, "rev-parse", "HEAD"]).decode().strip()
        for repo in [
            ".",
            "src/compiler",
            "zx-runtime",
            "modules/python",
            "modules/python-datetime",
            "modules/python-itertools",
            "modules/python-pathlib",
            "modules/python-collections",
            "modules/python-argparse",
            "modules/numpy",
            "modules/javascript",
            "modules/time",
            "modules/lua",
        ]
    }
    tools = {tool.name: digest(tool.read_bytes()) for tool in (COMPILER, RUNNER)}
    with tempfile.TemporaryDirectory(prefix="coverage-bench-") as tmp:
        bench = Comparison(Path(tmp), args.runs)
        versions.update(python_cases(bench, args.refs.resolve(), args.groups) or {})
        additional(bench, args.refs.resolve(), args.groups, versions)
        rows = bench.rows
    report = {
        "measured": datetime.now(UTC).isoformat(),
        "versions": versions,
        "cpu": next(
            line.split(":", 1)[1].strip()
            for line in Path("/proc/cpuinfo").read_text().splitlines()
            if line.startswith("model name")
        ),
        "runs": args.runs,
        "pins": pins,
        "tools": tools,
        "cases": rows,
    }
    args.output.write_text(json.dumps(report, indent=2) + "\n")
    for group in sorted({r["group"] for r in rows}):
        cases = [r for r in rows if r["group"] == group]
        good = [r for r in cases if "error" not in r]
        print(
            group,
            len(good),
            "/",
            len(cases),
            "median ZX/original",
            median(r["zx_over_original"] for r in good) if good else "-",
        )
    return int(not rows or any("error" in r for r in rows))


if __name__ == "__main__":
    sys.exit(main())
