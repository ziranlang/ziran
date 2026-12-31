#!/usr/bin/env python3
"""Full-application benchmark: Shovey, production ZX player vs stock LÖVE 11.5.

Builds the current production player (scripts/player.py linux), then measures
an instrumented image with the same production runtime and assets. The scratch
entry wraps the unchanged game. Runs use a private Xvfb display with
per-frame timing, peak process RSS and explicit validation checks. Stock
LÖVE executes the same Lua and assets with an in-process binding for the
compiled service modules. No report is published unless both games finish.

Writes website/site/assets/shovey-benchmarks-linux.json (schema 1). Never commits.
"""

import argparse
from bisect import bisect_right
from collections import Counter
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import math
import os
from pathlib import Path
import platform as host_platform
import queue
import re
from statistics import median
import shutil
import shlex
import select
import signal
import subprocess
import sys
import tempfile
import threading
import time
import tomllib
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
APP = ROOT.parents[1] / "waozi" / "shovey"
BENCH = HERE / "bench"
DEFAULT_JSON = ROOT / "website/site" / "assets" / "shovey-benchmarks-linux.json"
SCRUB_ENV = (
    "DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS",
    "SESSION_MANAGER", "GDK_DISPLAY", "ZIRAN_EXECUTION_PROFILE", "ZIRAN_CPU_PROFILE",
    "ZIRAN_HEAP_PROFILE", "SHOVEY_VERIFY_ROUTES",
)
ZX_TIMEOUT = 180
LOVE_TIMEOUT = 180


def sha256(path):
    digest = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for block in iter(lambda: stream.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def load_metadata_helper():
    spec = importlib.util.spec_from_file_location(
        "bench_platform", ROOT / "tests" / "benchmarks" / "lib" / "platform.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def git(repo, *arguments):
    return subprocess.check_output(
        ["git", *arguments], cwd=repo, text=True).strip()


def revision(repo, *paths):
    return {
        "commit": git(repo, "rev-parse", "HEAD"),
        "dirty": bool(git(repo, "status", "--porcelain", "--", *paths)),
        "paths": list(paths),
    }


def stats(values):
    if not values:
        return None
    ordered = sorted(values)
    count = len(ordered)
    mean = sum(ordered) / count
    if count % 2:
        median = ordered[count // 2]
    else:
        median = (ordered[count // 2 - 1] + ordered[count // 2]) / 2
    rank = min(count, max(1, math.ceil(0.95 * count)))
    variance = sum((value - mean) ** 2 for value in ordered) / count
    return {
        "n": count,
        "mean": mean,
        "median": median,
        "p95": ordered[rank - 1],
        "min": ordered[0],
        "max": ordered[-1],
        "stddev": variance ** 0.5,
    }


def love_version():
    result = subprocess.run(["love", "--version"], capture_output=True, text=True)
    if result.returncode != 0 or not result.stdout.startswith("LOVE 11.5 "):
        raise SystemExit(f"stock LÖVE 11.5 is required: {result.stdout.strip()}")
    return result.stdout.strip()


def luajit_headers():
    """Validate the comparison bridge's actual headers before building a player."""
    flags = os.environ.get('LUAJIT_CFLAGS')
    if flags is None:
        result = subprocess.run(['pkg-config', '--cflags', 'luajit'], capture_output=True, text=True)
        if result.returncode:
            raise SystemExit('Stock LÖVE comparison needs LuaJIT development headers. '
                             'Install libluajit-5.1-dev or set LUAJIT_CFLAGS to their include flags.')
        flags = result.stdout.strip()
    compiler = shlex.split(os.environ.get('CC', 'cc'))
    command = compiler + shlex.split(flags) + ['-x', 'c', '-fsyntax-only', '-']
    source = '#include <lua.h>\n#include <lauxlib.h>\n#include <luajit.h>\n'
    result = subprocess.run(command, input=source, capture_output=True, text=True)
    if result.returncode:
        raise SystemExit('LuaJIT bridge header check failed:\n' + result.stderr)
    dependencies = subprocess.check_output(compiler + shlex.split(flags) + ['-x', 'c', '-M', '-'],
                                           input=source, text=True)
    paths = shlex.split(dependencies.replace('\\\n', ' '))[1:]
    return {'cflags': flags, 'headers': {str(Path(p).resolve()): sha256(p) for p in paths
                                        if Path(p).is_file()}}


def relocate_links(tree):
    """Resolve the copied project's links once, before either scratch build."""
    config = tree / "ziran.local.toml"
    if not config.exists():
        return
    links = tomllib.loads(config.read_text(encoding="utf-8")).get("links", {})
    if not links:
        return
    # The compiler resolves relative links against the project root. Both the
    # scored copy and its nested phase copy must point at the original packages.
    lines = ["[links]"]
    for name, target in links.items():
        directory = (APP / target).resolve(strict=True)
        if not directory.is_dir():
            raise NotADirectoryError(directory)
        lines.append(f"{json.dumps(name)} = {json.dumps(str(directory), ensure_ascii=False)}")
    config.write_text("\n".join(lines) + "\n", encoding="utf-8")


def game_inputs(tree):
    """Record relative names and hashes only, including the private link file."""
    return {path.relative_to(tree).as_posix(): sha256(path)
            for path in sorted(tree.rglob("*"))
            if path.is_file() and "build" not in path.relative_to(tree).parts}


def stage_scratch(scratch):
    """Copy the current app tree and wrap its real entry with bench hooks."""
    tree = scratch / "shovey"
    if tree.exists():
        shutil.rmtree(tree)
    scratch.mkdir(parents=True, exist_ok=True)

    def ignore(directory, names):
        skipped = {".git", ".kanban", "build", "backup", "work", "fastlane", "node_modules"}
        if Path(directory) == APP:
            skipped.add("docs")
        return skipped & set(names)

    shutil.copytree(APP, scratch / "shovey", ignore=ignore)
    relocate_links(tree)
    shutil.copytree(BENCH, tree / "bench")
    original = (tree / "main.lua").read_text()
    (tree / "main.lua").write_text(
        'require("bench/boot")\n'
        + original
        + 'require("bench/hooks").install()\n'
    )
    (tree / "build").mkdir()
    return tree


def build_environment(compiler):
    environment = dict(os.environ)
    environment["MAKEFLAGS"] = "-j1"
    environment["ZIRAN"] = str(compiler)
    environment["ZIRAN_ROOT"] = str(ROOT)
    environment["BUILD_DIR"] = str(ROOT / "build")
    environment.setdefault("TMPDIR", "/mnt/storage/Projects/tmp")
    return environment


def build_production(log_path, out, aot, compiler):
    """Production player pipeline in the real app checkout: launcher,
    packaged ZX runtime, image, assets zip, release tar, verified
    receipt. Package sizes and revisions come from these artifacts."""
    environment = build_environment(compiler)
    started = time.perf_counter()
    command = ["sh", ROOT / "tools/native-env", sys.executable, "scripts/player.py", "linux"]
    if aot:
        command += ["--zx01-aot", out]
    with Path(log_path).open("w") as log:
        build = subprocess.run(
            command,
            cwd=APP, env=environment, stdout=log, stderr=subprocess.STDOUT)
    seconds = time.perf_counter() - started
    if build.returncode != 0:
        tail = Path(log_path).read_text()[-2000:]
        raise SystemExit(f"ZX production build failed:\n{tail}")
    for name in ("shovey", "shovey.zx", "shovey-assets.zip", "shovey.json"):
        if not (out / name).exists():
            raise SystemExit(f"ZX build did not produce {name}")
    return seconds


def build_instrumented_image(tree, log_path, image_format, compiler):
    """Compile the wrapped entry with the same production compiler into the
    scratch tree. ziran install restores the locked packages for the fresh
    project cache first (ziran/love then links the current local module)."""
    environment = build_environment(compiler)
    with Path(log_path).open("a") as log:
        # stage_scratch copies the production modules and installation stamp.
        # Restore missing host inputs once per lock at this scratch path.
        stamp = (tree / "modules/.ziran-installed").read_text().strip()
        cache = Path(environment.get("XDG_CACHE_HOME", Path.home() / ".cache"))
        project = hashlib.sha256(str(tree.resolve()).encode()).hexdigest()
        if not (cache / "ziran/projects" / project / "packages" / stamp).is_dir():
            # Reuse the exact installed lock cache from the canonical app. This
            # is the same operation as the separate phase replay, not a source
            # substitution or a package-version update.
            original = hashlib.sha256(str(APP.resolve()).encode()).hexdigest()
            installed = cache / 'ziran/projects' / original / 'packages' / stamp
            if not installed.is_dir():
                raise SystemExit('Missing canonical Shovey lock cache; run ziran install in the game checkout')
            shutil.copytree(installed, cache / 'ziran/projects' / project / 'packages' / stamp)
        image = subprocess.run(
            [environment["ZIRAN"], "build", str(tree / "main.lua"),
             "--target", "zx",
             "-o", str(tree / "build" / "shovey.zx")],
            cwd=tree, env=environment, stdout=log, stderr=subprocess.STDOUT)
    if image.returncode != 0:
        tail = Path(log_path).read_text()[-2000:]
        raise SystemExit(f"instrumented image build failed:\n{tail}")
    with (tree / "build" / "shovey.zx").open("rb") as stream:
        if stream.read(4) != image_format.encode("ascii"):
            raise SystemExit(f"expected a {image_format} instrumented image")


def assemble_runtime(tree, player, aot, log_path, compiler):
    """Lay out the production launcher, runtime bundle and assets beside the
    instrumented image, exactly like the installed player."""
    out = tree / "build"
    out.mkdir(exist_ok=True)
    runtime = out / "shovey-runtime"
    shutil.copytree(player / "shovey-runtime", runtime)
    if aot:
        # The wrapper changes the linked image. Recompile its functions with
        # the production packager, retaining identical providers and assets.
        config = json.loads((runtime / "launch.json").read_text())
        if config.get("aot") != "program.so":
            raise SystemExit("Linux player missing AOT configuration")
        code = runtime / config["aot"]
        code.unlink()
        started = time.perf_counter()
        with log_path.open("a") as log:
            result = subprocess.run([compiler, "build", out / "shovey.zx",
                                     "--target", "aot", "-o", code], cwd=tree,
                                    env=build_environment(compiler), stdout=log, stderr=log)
        if result.returncode:
            raise SystemExit(f"instrumented AOT compilation failed:\n{log_path.read_text()[-2000:]}")
        for path in (player / "shovey-runtime").rglob("*"):
            relative = path.relative_to(player / "shovey-runtime")
            if path.is_file() and relative != Path("program.so"):
                if sha256(path) != sha256(runtime / relative):
                    raise SystemExit(f"Packaged runtime changed at {relative}")
        seconds = time.perf_counter() - started
    else:
        config = json.loads((runtime / "launch.json").read_text())
        if config.pop("aot", None) != "program.so":
            raise SystemExit("Expected the production ZX01 package")
        (runtime / "program.so").unlink()
        (runtime / "launch.json").write_text(json.dumps(config) + "\n")
    shutil.copyfile(player / "shovey-assets.zip", out / "shovey-assets.zip")
    launcher = out / "shovey"
    shutil.copyfile(player / "shovey", launcher)
    launcher.chmod(0o755)
    return seconds if aot else None


def provider_config(tree):
    # The bridge loads a service-only image. Its libraries are shared with
    # the game, but the game code is bound exclusively to the game image.
    runtime = tree / "build/shovey-runtime"
    game = json.loads((runtime / "launch.json").read_text())
    base = runtime.relative_to(tree.parent)
    # The runner resolves the implicit data provider beside the loading bridge.
    (tree.parent / "zx-data.so").symlink_to(base / "zx-data.so")
    libraries = [{**item, "path": str(base / item["path"])} for item in game["libraries"]]
    config = {"root": str(base / game["root"]), "image": "providers.zx", "libraries": libraries}
    (tree.parent / "providers.json").write_text(json.dumps(config, indent=2) + "\n")


def build_providers(tree, compiler):
    luajit_headers()
    provider_config(tree)
    source = tree / "providers.lua"
    shutil.copyfile(HERE / source.name, source)
    environment = build_environment(compiler)
    subprocess.run([compiler, "build", source, "-o", tree.parent / "providers.zx"],
                   check=True, cwd=tree, env=environment)
    subprocess.run(["make", "-j1", "-s", "-f", HERE / "bridge.mk", "shovey-bridge",
                    f"BRIDGE={tree.parent / 'shovey.so'}"], check=True, cwd=ROOT,
                   env=environment)


def build_love_package(tree):
    """Package the same game for stock LÖVE with source-relative Lua imports.
    Only the scratch entry gains a loader; game sources remain unchanged."""
    package = tree.parent / "shovey.love"
    shutil.copyfile(tree / "build/shovey-assets.zip", package)
    with zipfile.ZipFile(package, "a", compression=zipfile.ZIP_DEFLATED) as archive:
        for folder in (tree / "game", tree / "bench"):
            for path in sorted(folder.rglob("*.lua")):
                archive.write(path, path.relative_to(tree).as_posix())
        archive.write(tree / "conf.lua", "conf.lua")
        archive.writestr("main.lua", (tree / "main.lua").read_text().replace(
            'require("bench/boot")', 'require("bench/boot")\nrequire("bench/stock-require")', 1))
        archive.write(HERE / "stock-require.lua", "bench/stock-require.lua")
        files = len(archive.namelist())
    return {"path": str(package), "bytes": package.stat().st_size,
            "sha256": sha256(package), "files": files}


def scrubbed_environment(**extra):
    environment = {key: value for key, value in os.environ.items()
                   if key not in SCRUB_ENV}
    environment["HARMONY_DESKTOP_RECOVERY"] = "0"
    environment.update(extra)
    return environment


def start_xvfb():
    # Let Xvfb reserve an unused display atomically and signal readiness.
    process = subprocess.Popen(
        ["Xvfb", "-displayfd", "1", "-screen", "0", "1024x1024x24",
         "-nolisten", "tcp", "-noreset"],
        env=scrubbed_environment(), stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    try:
        with process.stdout as stream:
            if not select.select([stream], [], [], 10)[0]:
                raise SystemExit("Xvfb did not report a private display")
            number = stream.readline().strip()
            if not number.isdigit() or process.poll() is not None:
                raise SystemExit("Xvfb failed to start")
            return process, f":{int(number)}"
    except BaseException:
        process.kill()
        process.wait()
        raise


def read_output(stream, lines):
    for line in iter(stream.readline, ""):
        lines.put(line)
    lines.put(None)


def drain(stream, chunks):
    tail = ""
    for block in iter(lambda: stream.read(4096), ""):
        tail = (tail + block)[-4000:]
    chunks.append(tail)


def run_one(command, run_home, timeout, profile=None, cpu=None, heap=None, campaign=False):
    """Run one participant under its private Xvfb display and report peak RSS
    from getrusage (ru_maxrss via os.wait4). Returns wall timing, exit code,
    peak RSS and captured output."""
    run_home.mkdir(parents=True, exist_ok=True)
    data_home = run_home / "data"
    data_home.mkdir(exist_ok=True)
    environment = scrubbed_environment(
        HOME=str(run_home), XDG_DATA_HOME=str(data_home),
        LIBGL_ALWAYS_SOFTWARE="1", LP_NUM_THREADS="2", vblank_mode="0",
        XDG_CONFIG_HOME=str(run_home / "config"), XDG_CACHE_HOME=str(run_home / "cache"),
        ARCADE_DATA=str(run_home / "arcade"))
    if campaign:
        environment["SHOVEY_VERIFY_ROUTES"] = "1"
    if profile is not None:
        environment["ZIRAN_EXECUTION_PROFILE"] = str(profile)
    if heap is not None:
        environment["ZIRAN_HEAP_PROFILE"] = str(heap)
    if cpu is not None:
        environment["ZIRAN_CPU_PROFILE"] = str(cpu)
    xvfb, environment["DISPLAY"] = start_xvfb()
    lines = queue.Queue()
    started = time.perf_counter()
    process = None
    usage = None
    try:
        process = subprocess.Popen(
            command,
            env=environment, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True, start_new_session=True)
        reader = threading.Thread(target=read_output, args=(process.stdout, lines))
        reader.daemon = True
        reader.start()
        stderr_chunks = []
        stderr_reader = threading.Thread(target=drain, args=(process.stderr, stderr_chunks))
        stderr_reader.daemon = True
        stderr_reader.start()
        first_frame_ms = None
        stdout_tail = []
        deadline = started + timeout
        timed_out = False
        while True:
            remaining = deadline - time.perf_counter()
            if remaining <= 0:
                timed_out = True
                try:
                    os.killpg(os.getpgid(process.pid), signal.SIGKILL)
                except (ProcessLookupError, PermissionError):
                    process.kill()
                break
            try:
                line = lines.get(timeout=min(remaining, 1.0))
            except queue.Empty:
                continue
            if line is None:
                break
            if line.startswith("BENCH\t"):
                fields = line.split("\t")
                if fields[1] == "FIRST_FRAME" and first_frame_ms is None:
                    first_frame_ms = (time.perf_counter() - started) * 1000
            if len(stdout_tail) < 40 or (campaign and line.startswith(("level ", "replayed "))):
                stdout_tail.append(line.rstrip())
        try:
            while True:
                pid, status, usage = os.wait4(process.pid, os.WNOHANG)
                if pid:
                    break
                if time.perf_counter() >= deadline:
                    timed_out = True
                    try:
                        os.killpg(process.pid, signal.SIGKILL)
                    except ProcessLookupError:
                        pass
                time.sleep(0.01)
            exitcode = os.waitstatus_to_exitcode(status)
        except ChildProcessError:
            exitcode = process.returncode if process.returncode is not None else -1
            usage = None
        seconds = time.perf_counter() - started
        process.returncode = exitcode
        # Reaped children can leave group members holding the pipes.
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except (ProcessLookupError, PermissionError):
            pass
        reader.join(timeout=2)
        stderr_reader.join(timeout=2)
        stderr_tail = stderr_chunks[0][-1500:] if stderr_chunks else ""
    finally:
        if process is not None:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            if process.returncode is None:
                process.wait()
        xvfb.terminate()
        try:
            xvfb.wait(timeout=5)
        except subprocess.TimeoutExpired:
            xvfb.kill()
            xvfb.wait()
    peak_rss = usage.ru_maxrss * 1024 if usage is not None else None
    return {
        "exit_code": process.returncode,
        "seconds": seconds,
        "cpu_ms": (usage.ru_utime + usage.ru_stime) * 1000 if usage else None,
        "timed_out": timed_out,
        "first_frame_ms": first_frame_ms,
        "peak_rss_bytes": peak_rss,
        "stdout_tail": stdout_tail,
        "stderr_tail": stderr_tail.strip(),
        "samples": find_samples(data_home, run_home),
    }


def find_samples(data_home, run_home):
    for root in (data_home, run_home):
        for path in root.rglob("bench-samples.json"):
            try:
                samples = json.loads(path.read_text())
                samples["checkpoint"] = sha256(path.with_name("local.campaign"))
                return samples
            except (OSError, json.JSONDecodeError):
                continue
    return None


def run_valid(result):
    samples = result["samples"]
    if (result["timed_out"] or result["exit_code"] != 0 or samples is None
            or result["peak_rss_bytes"] is None
            or result["first_frame_ms"] is None):
        return False
    required = {"campaign-count", "title-page", "fresh-profile-level",
                "authored-solution", "level-won", "move-count",
                "checkpoint-saved", "completed", "updates-declined",
                "result-screen", "move-samples"}
    checks = samples.get("checks", [])
    if (not isinstance(checks, list) or not checks
            or not required.issubset({check.get("id") for check in checks})
            or not all(check.get("ok") is True for check in checks)
            or samples.get("won") is not True or samples.get("lost") is not False):
        return False
    total = samples.get("framesTotal", 0)
    if not isinstance(total, int) or not 1 < total <= samples.get("frameCap", 0):
        return False
    for key, count in [("intervalsUs", total - 1), ("updatesUs", total),
                       ("drawsUs", total)]:
        values = samples.get(key)
        if (not isinstance(values, list) or len(values) != count
                or not all(isinstance(x, (int, float)) and math.isfinite(x)
                           and x >= 0 for x in values)):
            return False
    moves = samples.get("moveTimings", [])
    if len(moves) != samples.get("moves") or not moves or not samples.get("checkpoint"):
        return False
    for move in moves:
        if not 1 < move["frame"] <= total or not all(
                math.isfinite(move[k]) and move[k] >= 0 for k in ("total", "encode", "reload", "write")):
            return False
    for key in ("campaign", "json", "atlas", "atlasJson", "images"):
        value = samples.get("loadParts", {}).get(key)
        # Levels and sprites are prebuilt files, so loading may parse no JSON.
        if (not isinstance(value, (int, float)) or not math.isfinite(value)
                or value < 0 or value == 0 and key not in ("json", "atlasJson")):
            return False
    for key in ("entryEvaluationMs", "firstDrawCompletedMs", "loadMs", "solveMs"):
        value = samples.get(key)
        if not isinstance(value, (int, float)) or not math.isfinite(value) or value < 0:
            return False
    return result["peak_rss_bytes"] > 0 and result["first_frame_ms"] > 0


def run_record(index, result):
    samples = result["samples"]
    record = {
        "run": index,
        "exit_code": result["exit_code"],
        "seconds": round(result["seconds"], 6),
        "timed_out": result["timed_out"],
    }
    if not run_valid(result):
        record["error"] = result["stderr_tail"] or "scenario validation failed"
        record["stdout_tail"] = result["stdout_tail"]
        record["validation"] = {"passed": False}
        record["samples"] = samples
        return record
    intervals = [value / 1000 for value in samples["intervalsUs"]]
    updates = [value / 1000 for value in samples["updatesUs"]]
    draws = [value / 1000 for value in samples["drawsUs"]]
    total = samples["framesTotal"]
    record.update({
        "cpu_ms": round(result["cpu_ms"], 3),
        "startup": {
            "process_to_first_draw_completed_ms": round(result["first_frame_ms"], 3),
            "entry_evaluation_ms": samples["entryEvaluationMs"],
            "entry_completion_to_first_draw_completed_ms": samples["firstDrawCompletedMs"],
            "love_load_ms": samples["loadMs"],
            "parts_ms": samples["loadParts"],
        },
        "lua_jit": samples.get("luaJit"),
        "jit_enabled": samples.get("jitEnabled"),
        "solve_ms": samples["solveMs"],
        "moves_ms": samples["moveTimings"],
        "frames": {
            "total": samples["framesTotal"],
            "recorded": len(intervals),
            "frame_cap": samples["frameCap"],
            "intervals_ms": intervals,
            "updates_ms": updates,
            "draws_ms": draws,
            "stats": {
                "interval_ms": stats(intervals),
                "update_ms": stats(updates),
                "draw_ms": stats(draws),
            },
            "interval_boundary": "draw completion to draw completion; the first frame "
                                 "is excluded from intervals and jank",
            "all_frames": {
                "interval_ms": {key: samples["intervalsAll"][key]
                                for key in ("n", "sum", "sumSq", "min", "max")},
                "update_ms": {key: samples["updatesAll"][key]
                              for key in ("n", "sum", "sumSq", "min", "max")},
                "draw_ms": {key: samples["drawsAll"][key]
                            for key in ("n", "sum", "sumSq", "min", "max")},
            },
        },
        "jank": {
            "frames": samples["jankFrames"],
            "percent": round(samples["jankFrames"] * 100 / max(total - 1, 1), 4),
            "threshold_ms": samples["jankThresholdMs"],
        },
        "memory": {
            "peak_rss_bytes": result["peak_rss_bytes"],
            "heap_samples": samples["memorySamples"],
            "note": samples["heapNote"],
        },
        "game": {
            "level": samples.get("level"),
            "moves": samples.get("moves"),
            "won": samples.get("won"),
            "lost": samples.get("lost"),
            "player_cell": samples.get("playerCell"),
            "solution_digits": samples.get("solutionDigits"),
            "keys": [move["key"] for move in samples["moveTimings"]],
            "checkpoint_sha256": samples["checkpoint"],
            "result_frames": samples["resultFrames"],
            "frames": total,
        },
        "validation": {
            "passed": run_valid(result),
            "checks": samples["checks"],
        },
        "events": samples["events"],
    })
    return record


def metric(metric_id, name, unit, group, description, samples):
    return {
        "id": metric_id,
        "name": name,
        "unit": unit,
        "lowerIsBetter": True,
        **samples,
        "samplesNote": "One value per validated run. The raw report includes all frames and moves.",
        "description": description,
        "group": group,
    }


def top_functions(image, counts, compiler):
    # Resolve IDs from the exact wrapped entry. Its link order can differ from
    # the production image. Runtime-loaded code has no static function ID.
    info = json.loads(subprocess.check_output(
        [compiler, "inspect", image, "--details"], cwd=ROOT, env=build_environment(compiler)))
    functions = info["functionTable"]
    ranked = []
    for index, (interpreted, compiled) in counts.items():
        if index == "loaded":
            continue
        if not index.isdecimal() or int(index) >= len(functions):
            raise SystemExit(f"Unknown profile function ID {index}")
        fn = functions[int(index)]
        module = info["modules"][fn["module"]]["id"]
        # External source IDs may include private checkout directories.
        if module.startswith(("/", "../")):
            module = Path(module).name
        ranked.append({"id": int(index), "module": module,
                       "name": fn["name"], "entries": interpreted + compiled})
    return sorted(ranked, key=lambda row: (-row["entries"], row["id"]))[:10]


def sampled_cpu(path, library):
    # Local symbols in the generated library include the linked function ID.
    # Resolve only within the symbol size. Never charge alignment or another
    # object to the preceding function.
    segments = []
    symbols = subprocess.check_output(["nm", "-S", "--defined-only", library], text=True)
    for line in symbols.splitlines():
        fields = line.split()
        if len(fields) != 4 or fields[2] not in ("t", "T") or not fields[3].startswith("fn_"):
            continue
        name = fields[3].split(".", 1)[0]
        index = name.rsplit("_", 1)[-1]
        if index.isdecimal():
            start = int(fields[0], 16)
            segments.append((start, start + int(fields[1], 16), int(index)))
    if not segments:
        raise SystemExit("No linked function symbols for the CPU profile")
    segments.sort()
    starts = [segment[0] for segment in segments]
    objects, functions, helpers = Counter(), Counter(), Counter()
    with path.open() as stream:
        header = stream.readline().split()
        if header[:3] != ["#", "launch-thread-cpu", "interval_us=1000"] or len(header) != 6:
            raise SystemExit("Invalid CPU profile header")
        counts = dict(field.split("=") for field in header[3:])
        if stream.readline().strip() != "object\toffset\tsymbol":
            raise SystemExit("Invalid CPU profile columns")
        for line in stream:
            obj, offset, symbol = line.rstrip("\n").split("\t")
            objects[obj] += 1
            if obj == library.name:
                pc = int(offset, 16)
                i = bisect_right(starts, pc) - 1
                if i >= 0 and pc < segments[i][1]:
                    functions[segments[i][2]] += 1
            elif symbol != "?":
                helpers[(obj, symbol)] += 1
    total = sum(objects.values())
    if not total or total != int(counts["samples"]) or total >= int(counts["limit"]):
        raise SystemExit("Incomplete launch-thread CPU profile")
    return {"scope": "separate replay, launch thread CPU, excluding teardown and blocked time",
            "interval_us": 1000, "overruns": int(counts["overruns"]), "samples": total,
            "objects": dict(objects.most_common()),
            "program_sha256": sha256(library), "functions": dict(functions.most_common()),
            "top_symbols": [{"object": obj, "name": name, "samples": n}
                            for (obj, name), n in helpers.most_common(20)]}


def read_heap_profile(path):
    heap = json.loads(path.read_text())
    keys = {"schema", "allocated_objects", "accounted_bytes", "peak_objects", "end_objects",
            "collections", "gc_ns", "longest_gc_ns"}
    if (not isinstance(heap, dict) or set(heap) != keys or
            any(type(v) is not int or v < 0 for v in heap.values()) or heap["schema"] != 1 or
            not heap["allocated_objects"] >= heap["peak_objects"] >= heap["end_objects"] or
            heap["gc_ns"] < heap["longest_gc_ns"] or
            (not heap["collections"] and heap["gc_ns"])):
        raise SystemExit("Invalid ZX heap profile")
    return heap


def execution_profile(command, scratch, expected, compiler, sample_cpu=False):
    # Keep the diagnostic run outside both sets of timed samples.
    folder = scratch / "runs" / "diagnostic"
    path = folder / "entries.tsv"
    cpu = folder / "cpu.tsv" if sample_cpu else None
    heap = folder / "heap.json"
    result = run_one(command, folder / "home", ZX_TIMEOUT, profile=path, cpu=cpu, heap=heap)
    record = run_record(0, result)
    if not record["validation"]["passed"] or record["game"] != expected:
        raise SystemExit("Execution profile did not reproduce the measured game")
    rows = path.read_text().splitlines()
    if not rows or rows[0] != "function_id\tinterpreted\tcompiled":
        raise SystemExit("Invalid execution profile")
    counts = {}
    for row in rows[1:]:
        index, interpreted, compiled = row.split("\t")
        counts[index] = [int(interpreted), int(compiled)]
    interpreted = sum(row[0] for row in counts.values())
    compiled = sum(row[1] for row in counts.values())
    if not interpreted and not compiled:
        raise SystemExit("Execution profile recorded no ZX calls")
    tier = "mixed" if interpreted and compiled else "compiled" if compiled else "interpreted"
    print(f"ZX execution tier {tier}: {interpreted} interpreted and {compiled} compiled calls")
    report = {
        "scope": "separate untimed replay, root runtime closure entries",
        "tier": tier, "interpreted": interpreted, "compiled": compiled,
        "columns": ["interpreted", "compiled"], "functions": counts,
        "top_by_entries": top_functions(scratch / "shovey/build/shovey.zx", counts, compiler),
        "replay_seconds": record["seconds"],
        "heap": read_heap_profile(heap),
    }
    if cpu:
        report["cpu"] = sampled_cpu(cpu, scratch / "shovey/build/shovey-runtime/program.so")
    return report


def check_campaign_reference(levels, digest):
    # The reference hashes complete level rows joined with LF, no final LF.
    if (len(levels) != 176 or sum(level["actions"] for level in levels) != 25792
            or digest != "9bb4ad0d3fcc6946ea507fd7c52633dd22dff07d0ce05b20754e97364f3ea7de"):
        raise ValueError("Campaign differs from the 176-board reference")


def campaign_replay(commands, scratch, pairs):
    """Run the game's authored routes separately from its rendered benchmark."""
    runs = {"zx": [], "love": []}
    reference = None
    levels = []
    for index in range(1, pairs + 1):
        order = ("zx", "love") if index % 2 else ("love", "zx")
        for position, key in enumerate(order, 1):
            home = scratch / "campaign" / f"{key}-{index}" / "home"
            result = run_one(commands[key], home,
                             ZX_TIMEOUT if key == "zx" else LOVE_TIMEOUT, campaign=True)
            lines = result["stdout_tail"]
            rows = [line for line in lines if line.startswith("level ")]
            summary = [line for line in lines if line.startswith("replayed ")]
            if (result["timed_out"] or result["exit_code"] != 0 or not result["peak_rss_bytes"]
                    or len(rows) != 176 or summary != ["replayed 176 levels: 176 won, 0 failed"]):
                raise SystemExit(f"{key} campaign {index} failed: {summary}, {len(rows)} levels, "
                                 f"{result['stderr_tail'][-500:]}")
            if reference is None:
                reference = rows
                for expected, row in zip([*range(1, 176), 1003], rows):
                    match = re.fullmatch(r"level (\d+) won=true actions=(\d+) changed=(\d+) moves=(\d+) state=(.+)", row)
                    if not match or int(match[1]) != expected:
                        raise SystemExit(f"Invalid campaign level {expected}: {row[:120]}")
                    actions, changed, moves = map(int, match.group(2, 3, 4))
                    if not 0 < changed <= actions or moves < 1:
                        raise SystemExit(f"Invalid campaign counters at level {expected}")
                    levels.append({"level": expected, "actions": actions, "changed": changed,
                                   "moves": moves, "state_sha256": hashlib.sha256(match[5].encode()).hexdigest()})
                digest = hashlib.sha256("\n".join(rows).encode()).hexdigest()
                check_campaign_reference(levels, digest)
            if rows != reference:
                level = next(i for i, row in enumerate(rows) if row != reference[i])
                raise SystemExit(f"{key} campaign {index} differs at level {levels[level]['level']}")
            runs[key].append({"index": index, "position": position,
                              "elapsed_us": round(result["seconds"] * 1000000),
                              "cpu_us": round(result["cpu_ms"] * 1000),
                              "peak_rss_bytes": result["peak_rss_bytes"],
                              "rows_sha256": digest})
            print(f"{key} campaign {index}: {len(rows)} wins in {result['seconds']:.6f} s")
    return {"harness_sha256": sha256(__file__), "levels": levels, "runs": runs,
            "measured": datetime.now(timezone.utc).isoformat(timespec="seconds")}


def performance(runs):
    # The harness records whole microseconds. Compare integers before display rounding.
    times = {side: median(round(run["seconds"] * 1000000) for run in records)
             for side, records in runs.items()}
    if min(times.values()) <= 0:
        raise SystemExit("Invalid launch-to-exit measurement")
    eligible = len(runs["zx"]) == len(runs["love"]) == 7
    verdict = "met" if 2 * times["zx"] <= times["love"] else "missed"
    return {"metric": "process_ms", "target": 2, "pairs": len(runs["zx"]),
            "median_us": times, "speedup": times["love"] / times["zx"],
            "verdict": verdict if eligible else "diagnostic"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runs", type=int, default=7)
    parser.add_argument("--json", "--output", type=Path, default=DEFAULT_JSON)
    parser.add_argument("--keep", action="store_true",
                        help="keep the scratch tree under TMPDIR for debugging")
    tier = parser.add_mutually_exclusive_group()
    tier.add_argument("--zx01-aot", action="store_true",
                      help="build the native Linux player and compile the wrapped image separately")
    tier.add_argument("--zx01", action="store_true",
                      help="measure the ZX01 reference interpreter without AOT")
    parser.add_argument("--cpu-profile", action="store_true",
                        help="sample the native player during the untimed diagnostic replay")
    parser.add_argument("--campaign", action="store_true", help="also replay all stored campaign solutions")
    options = parser.parse_args()
    aot = not options.zx01
    if options.cpu_profile and not aot:
        parser.error("--cpu-profile requires AOT")
    if options.json.resolve() == DEFAULT_JSON.resolve():
        if not aot:
            parser.error("Reference execution requires a separate report via --json or --output")
        if options.runs != 7:
            parser.error("The public report needs seven pairs. Use --json or --output for other run counts.")
        options.cpu_profile = True
        options.campaign = True
    if options.runs < 1:
        parser.error("--runs must be positive")

    if not APP.is_dir():
        raise SystemExit("../../waozi/shovey is not checked out")
    if not shutil.which("Xvfb"):
        raise SystemExit("Xvfb is required for private displays")
    version = love_version()
    headers = luajit_headers()
    if "11.5" not in version:
        raise SystemExit(f"expected stock LÖVE 11.5, found: {version}")

    parent = Path(os.environ.get("TMPDIR", "/tmp")).resolve()
    parent.mkdir(parents=True, exist_ok=True)
    scratch_root = Path(tempfile.mkdtemp(prefix="shovey-benchmarks-", dir=parent))
    try:
        benchmark(options, version, aot, scratch_root, headers)
    finally:
        if options.keep:
            print(f"kept scratch tree at {scratch_root}")
        else:
            shutil.rmtree(scratch_root)


def check_capture_sources(manifest, stage):
    """Reject stale builds between stages, outside all timed pairs."""
    if manifest is None:
        return
    for name, expected in json.loads(Path(manifest).read_text())["files"].items():
        if not Path(name).is_file() or sha256(name) != expected:
            raise ValueError(f"Capture inputs changed before {stage}: {name}")


def benchmark(options, version, aot, scratch_root, headers=None):
    manifest = os.environ.pop("SHOVEY_CAPTURE_MANIFEST", None)
    image_format = "ZX01"
    bench_platform = load_metadata_helper()
    # Keep the compiler fixed even if a developer rebuilds during the two
    # native compilations. The launcher normally invokes make on each call.
    subprocess.run(["make", "-sr", "-j1", "build/ziran-compile"], cwd=ROOT, check=True)
    compiler = scratch_root / "ziran-compile"
    shutil.copy2(ROOT / "build/ziran-compile", compiler)
    log_path = scratch_root / "build-player.log"
    player = scratch_root / "player" if aot else APP / "build"
    build_seconds = build_production(log_path, player, aot, compiler)
    print(f"ZX production build finished in {build_seconds:.1f}s")
    tree = stage_scratch(scratch_root)
    print(f"staged scratch tree at {tree}")
    build_instrumented_image(tree, log_path, image_format, compiler)
    aot_seconds = assemble_runtime(tree, player, aot, log_path, compiler)
    build_providers(tree, compiler)
    love_package = build_love_package(tree)
    inputs = {
        "game": game_inputs(tree),
        "harness": {path.relative_to(HERE.parent).as_posix(): sha256(path)
                    for path in sorted(HERE.rglob("*"))
                    if path.is_file() and "__pycache__" not in path.parts},
        "compiler_sha256": sha256(compiler),
        "luajit": headers if headers is not None else luajit_headers(),
    }
    harness_revision = revision(ROOT, "tests/benchmarks/applications")
    inputs["harness_snapshot"] = (None if harness_revision["dirty"]
                                  else harness_revision["commit"])
    revisions = {"ziran": revision(ROOT, "src", "modules/love"),
                 "love": revision(ROOT / "modules/love", "."),
                 "shovey": revision(APP, ".")}

    receipt = json.loads((player / "shovey.json").read_text())
    runs = {"zx": [], "love": []}
    commands = {
        "zx": ["/bin/sh", str(tree / "build/shovey")],
        "love": ["stdbuf", "-oL", "-eL", "love", love_package["path"]],
    }
    check_capture_sources(manifest, "rendered replay")
    for index in range(1, options.runs + 1):
        order = ("zx", "love") if index % 2 else ("love", "zx")
        for position, key in enumerate(order, 1):
            home = scratch_root / "runs" / f"{key}-{index}" / "home"
            result = run_one(commands[key], home,
                             ZX_TIMEOUT if key == "zx" else LOVE_TIMEOUT)
            record = run_record(index, result)
            record["position"] = position
            if not record["validation"]["passed"] or result["samples"]["runtime"] != key:
                raise SystemExit(f"{key} run {index} failed: {str(record)[:2200]}")
            runs[key].append(record)
            print(f"{key} run {index}: first draw {result['first_frame_ms']:.1f} ms, "
                  f"solve {record['solve_ms']:.1f} ms, full run {record['seconds'] * 1000:.1f} ms, peak RSS {result['peak_rss_bytes']}")
    game = runs["zx"][0]["game"]
    if any(record["game"] != game for series in runs.values() for record in series):
        raise SystemExit("Mismatched input, checkpoint, final state or frame counts")

    if any(not run["jit_enabled"] or not run["lua_jit"] for run in runs["love"]):
        raise SystemExit("Stock LÖVE requires an active LuaJIT compiler")
    profile = execution_profile(commands["zx"], scratch_root, game, compiler, options.cpu_profile)
    if aot and (profile["tier"] != "compiled" or receipt["format"] != "ZX01"
                or receipt["aot_sha256"] != sha256(player / "shovey-runtime/program.so")
                or receipt["sha256"] != sha256(player / "shovey.zx")):
        raise SystemExit("AOT execution or package identity mismatch")
    score = performance(runs)
    score["configuration"] = "zx01-aot" if aot else image_format.lower()
    score["matches_production_format"] = receipt["format"] == image_format
    print(f"Launch to exit: {score['speedup']:.6f}×, 2× target {score['verdict']}")

    def per_run(selector):
        return {key: [round(selector(record), 4) for record in series]
                for key, series in runs.items()}

    def distribution(record, field, stat):
        return record["frames"]["stats"][field][stat]

    def move_median(record, field):
        return stats([move[field] for move in record["moves_ms"]])["median"]

    metrics = [
        metric("process_ms", "Launch to exit", "ms", "full game",
               "Wall time from process launch through startup, the level, the result "
               "screen and clean exit. Excludes building and starting the private display.",
               per_run(lambda r: r["seconds"] * 1000)),
        metric("cpu_ms", "Process CPU time", "ms", "full game",
               "User and system CPU time across all threads, including software rendering. "
               "Threads can work in parallel, so CPU time can exceed elapsed time. Excludes Xvfb.",
               per_run(lambda r: r["cpu_ms"])),
        metric("startup_first_draw_completed_ms", "First draw",
               "ms", "startup", "Wall time from process spawn to the first completed "
               "love.draw (the default loop presents immediately after), including "
               "runtime boot and entry evaluation.",
               per_run(lambda record: record["startup"]["process_to_first_draw_completed_ms"])),
        metric("entry_evaluation_ms", "Entry evaluation", "ms",
               "startup", "Time evaluating the unchanged main.lua between the benchmark "
               "boot marker and installation of its measurement hooks. Includes the stock LÖVE provider bridge. Excludes runtime boot.",
               per_run(lambda record: record["startup"]["entry_evaluation_ms"])),
        metric("load_ms", "Game loading", "ms", "startup", "Total time in love.load, including campaign and atlas loading.",
               per_run(lambda r: r["startup"]["love_load_ms"])),
        *[metric(f"load_{key}_ms", title, "ms", "startup", description,
                 per_run(lambda r: r["startup"]["parts_ms"][key]))
          for key, title, description in [
              ("campaign", "Campaign loading", "ReadCampaign parses and validates the level data."),
              ("json", "Campaign JSON", "Time inside json.decode during campaign loading, included above."),
              ("atlas", "Sprite atlas", "Read the atlas description, create textures and index sprites."),
              ("atlasJson", "Atlas JSON", "Time inside json.decode for sprite metadata, included in the atlas total."),
              ("images", "Atlas images", "Time inside love.graphics.newImage during atlas loading, included above."),
          ]],
        metric("solve_ms", "Level solve", "ms", "gameplay", "Elapsed time from the ready board to the winning update, including input, rendering and saves.",
               per_run(lambda r: r["solve_ms"])),
        metric("move_frame_ms", "Move frame · median", "ms", "gameplay", "Draw-to-draw intervals for frames that handle an authored move.",
               per_run(lambda r: stats([r["frames"]["intervals_ms"][m["frame"] - 2]
                                        for m in r["moves_ms"]])["median"])),
        *[metric(f"move_{key}_ms", title, "ms", "gameplay", description,
                 per_run(lambda r: move_median(r, key)))
          for key, title, description in [
              ("total", "Move handling · median", "Time in love.keypressed for a move. The game saves with a later picture, so saving is not included."),
              ("encode", "Checkpoint encoding · median", "Time in ShoveySave per move, including both campaign and route checkpoints, measured when the game saves."),
              ("reload", "Board reload · median", "Time inside ShoveyLoad while encoding checkpoints to compare against the original board. Included in encoding."),
              ("write", "Save writes · median", "Time in love.filesystem.write for a move's save. Includes file creation and close, without checkpoint encoding."),
          ]],
        metric("move_draw_ms", "Move drawing · median", "ms", "gameplay",
               "Time inside love.draw on frames that handle an authored move.",
               per_run(lambda r: stats([r["frames"]["draws_ms"][m["frame"] - 1]
                                        for m in r["moves_ms"]])["median"])),
        metric("frame_interval_median_ms", "Frame interval median", "ms", "frame-pacing",
               "Draw-completion to draw-completion boundaries under Xvfb software GL; "
               "not physical present timestamps and not display-refresh paced; the "
               "first frame is excluded.",
               per_run(lambda record: distribution(record, "interval_ms", "median"))),
        metric("frame_interval_p95_ms", "Frame interval p95", "ms", "frame-pacing",
               "95th percentile of per-frame draw-completion boundaries.",
               per_run(lambda record: distribution(record, "interval_ms", "p95"))),
        metric("update_median_ms", "Update · median", "ms", "update",
               "Time inside the game's real love.update callback per frame.",
               per_run(lambda record: distribution(record, "update_ms", "median"))),
        metric("update_p95_ms", "Update · p95", "ms", "update",
               "95th percentile of love.update time.",
               per_run(lambda record: distribution(record, "update_ms", "p95"))),
        metric("draw_median_ms", "Draw · median", "ms", "draw",
               "Time inside the game's real love.draw callback per frame.",
               per_run(lambda record: distribution(record, "draw_ms", "median"))),
        metric("draw_p95_ms", "Draw · p95", "ms", "draw",
               "95th percentile of love.draw time.",
               per_run(lambda record: distribution(record, "draw_ms", "p95"))),
        metric("jank_percent", "Jank frames", "percent", "frame-pacing",
               "Share of measured intervals (completed frames minus the first) whose "
               "draw-completion boundary exceeds 33.333 ms (below 30 fps).",
               per_run(lambda record: record["jank"]["percent"])),
        metric("peak_process_rss_bytes", "Peak RSS", "bytes", "memory",
               "Participant peak resident set size via getrusage ru_maxrss collected "
               "with os.wait4. This is a process peak, not a sum of concurrent processes.",
               per_run(lambda record: record["memory"]["peak_rss_bytes"])),
    ]

    release = player / "downloads" / f"shovey-v{receipt['version']}-linux-x86_64.tar.gz"
    if not release.is_file():
        raise SystemExit(f"ZX build did not produce {release.name}")
    artifacts = {
        "zx": {
            "image": {"format": receipt["format"], "bytes": (player / "shovey.zx").stat().st_size,
                      "sha256": sha256(player / "shovey.zx")},
            "assets_zip": {"bytes": (player / "shovey-assets.zip").stat().st_size,
                           "sha256": sha256(player / "shovey-assets.zip")},
            "launcher": {"bytes": (player / "shovey").stat().st_size, "sha256": sha256(player / "shovey")},
            "runtime_dir_bytes": sum(path.stat().st_size
                                     for path in (tree / "build/shovey-runtime").rglob("*")
                                     if path.is_file()),
            "release_tar_gz": {"bytes": release.stat().st_size, "sha256": sha256(release)},
            "bench_image": {"format": image_format, "bytes": (tree / "build/shovey.zx").stat().st_size,
                            "sha256": sha256(tree / "build/shovey.zx"),
                            "note": "instrumented entry compiled by the same production "
                                    "compiler; runs use the production runtime bundle "
                                    "and assets"},
            "runtime_files": {str(path.relative_to(tree / "build/shovey-runtime")):
                              {"bytes": path.stat().st_size, "sha256": sha256(path)}
                              for path in sorted((tree / "build/shovey-runtime").rglob("*"))
                              if path.is_file()},
            "build_seconds": round(build_seconds, 1),
            "receipt_version": receipt.get("version"),
        },
        "love": {"love_zip": {key: love_package[key]
                              for key in ("bytes", "sha256", "files")}},
    }

    if aot:
        artifacts["zx"]["aot"] = {
            "player_sha256": receipt["aot_sha256"],
            "bench_sha256": artifacts["zx"]["runtime_files"]["program.so"]["sha256"],
            "bench_package_seconds": round(aot_seconds, 3),
        }
    for name in ("providers.json", "providers.zx", "shovey.so"):
        path = tree.parent / name
        artifacts["love"][name] = {"bytes": path.stat().st_size, "sha256": sha256(path)}
    provider_bytes = sum(file["bytes"] for path, file in artifacts["zx"]["runtime_files"].items()
                         if path.startswith("providers/") or path == "zx-data.so")
    payload = {"zx": artifacts["zx"]["runtime_dir_bytes"] + artifacts["zx"]["bench_image"]["bytes"]
                     + artifacts["zx"]["launcher"]["bytes"],
               "love": sum(file["bytes"] for file in artifacts["love"].values())
                       + provider_bytes + Path(shutil.which("love")).stat().st_size}
    metrics.append(metric("payload_bytes", "Benchmark footprint", "bytes", "size",
                          "Instrumented engine executable, game, assets, service providers and bridge. "
                          "Excludes system libraries and unused distribution archives. One build per engine.",
                          {key: [value] for key, value in payload.items()}))
    metrics[-1]["samplesNote"] = "One build per participant. File sizes and hashes are in the raw report."
    document = {
        "schema": 1,
        "performance": score,
        "application": {
            "id": "shovey",
            "name": "Shovey",
            "repo": "https://git.waozi.xyz/waozi/shovey",
            "local": "../../waozi/shovey",
            "entry": "main.lua",
            "version": receipt.get("version"),
        },
        "measured": datetime.now(timezone.utc).isoformat(timespec="seconds"),
        "platform": bench_platform.metadata("linux", execution="native"),
        "host": {
            "cpu": bench_platform.host_cpu(),
            "kernel": host_platform.release(),
            "memory_bytes": int(next(line.split()[1] for line in
                                     Path("/proc/meminfo").read_text().splitlines()
                                     if line.startswith("MemTotal"))) * 1024,
            "display": "private Xvfb 1024x1024x24, software GL, no vertical sync",
            "audio": "Game audio enabled. Playback latency is outside this measurement.",
            "save_filesystem": subprocess.check_output(
                ["findmnt", "-n", "-o", "FSTYPE", "-T", scratch_root], text=True).strip(),
            "save_mount": subprocess.check_output(
                ["findmnt", "-n", "-o", "TARGET", "-T", scratch_root], text=True).strip(),
            "stock_lua": runs["love"][0]["lua_jit"],
        },
        "participants": {
            "zx": {
                "label": f"Ziran love module ({image_format} image, {profile['tier']} by ziran-run)",
                "execution": profile,
                "status": "measured",
                "revisions": revisions,
                "instrumentation": "scratch wrapper entry around the unmodified production main.lua",
            },
            "love": {
                "label": "Stock LÖVE 11.5 + LuaJIT with compiled Shovey services in process",
                "status": "measured",
                "version": version,
                "executable_sha256": sha256(shutil.which("love")),
                "revisions": revisions,
                "instrumentation": "Stock LÖVE runs the Lua game, input loop, graphics, audio and saves. "
                                   "The bridge loads the shared ZX services, including Entity and localization.",
            },
        },
        "validation": {
            "passed": True,
            "checks": {
                "runs_passed": 2 * options.runs,
                "runs_total": 2 * options.runs,
                "deterministic_across_runs": True,
                "end_state": game,
            },
            "referenceAvailable": True,
            "comparisonComputed": True,
        },
        "metrics": metrics,
        "inputs": inputs,
        "scenarios": [{
            "id": "classic-level-1",
            "name": "Classic level 1, deterministic authored-solution solve",
            "description": "Fresh profile boots to the title; the harness presses return, "
                           "replays the campaign's own authored solution for classic level 1 "
                           "as keyboard events through the real event queue and waits for the "
                           "real win state and result screen.",
            "conditions": [
                "campaign-count: the campaign exposes 175 levels",
                "title-page: boot lands on the title page",
                "fresh-profile-level: openLatest opens classic level 1",
                "updates-declined: the real first-run download dialog was declined",
                "authored-solution: the campaign carries a digit solution for the level",
                "level-won: the scripted solution wins the level",
                "move-count: game moves equal the solution digits",
                "checkpoint-saved: real gameplay wrote the local.campaign checkpoint",
                "completed: the run finished and quit cleanly",
                "result-screen: the game rendered the result view",
                "move-samples: each move has a timed key handler",
                "deterministic-across-runs: identical keys, frame counts, checkpoint hash and end state",
            ],
            "runs": runs,
        }],
        "artifacts": artifacts,
        "environment_notes": [
            "Runs use private Xvfb displays with DISPLAY/WAYLAND/XAUTHORITY/DBUS "
            "scrubbed from the environment; no visible desktop capture or mouse.",
            "Software GL (llvmpipe): frame intervals are not paced by a real display "
            "refresh; distributions measure the game plus runtime rendering work.",
            "Each run gets a fresh HOME/XDG_DATA_HOME, so no owner save data is read "
            "or written; the game's own checkpoint writes land inside the run home.",
            "Peak RSS is the participant process peak via getrusage ru_maxrss and os.wait4; "
            "Xvfb runs as a separate process outside that measurement.",
            "collectgarbage('count') on ZX reports heap slots (64 bytes each) as KB and is "
            "recorded only as a labeled estimate, never compared as real Lua memory.",
            "Each pair alternates launch order. Both run the default event loop with a 1/60 s simulation "
            "step. All recorded times use wall clocks. Nested timings must not be added to parent totals.",
            "Stock LÖVE uses the original Lua game and production assets. The in-process bridge runs "
            "the compiled providers only. Startup and RSS include its cost. Profile and Island are not exercised.",
        ],
    }

    if options.campaign:
        check_capture_sources(manifest, "campaign replay")
        document["campaign_replay"] = campaign_replay(commands, scratch_root, options.runs)
    options.json.parent.mkdir(parents=True, exist_ok=True)
    options.json.write_text(json.dumps(document, indent=1) + "\n")
    print(f"wrote {options.json} ({options.json.stat().st_size} bytes)")
    print(f"Validated {options.runs} pairs with identical checkpoints and game state")


if __name__ == "__main__":
    main()
