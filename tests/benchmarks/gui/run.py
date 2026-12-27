"""GUI application benchmarks on the Linux native renderer and the web build.

Per app the suite measures, for the current tree and an optional ZX01 baseline:

- cold start to first frame (launch to the first visible content change);
- steady frame cadence (p50/p90/p99 of intervals between visible content
  changes) during the app's scripted scroll and animation phases;
- input-to-frame latency for clicks, typing and wheel scrolling;
- CPU time per frame and peak resident set size;
- packaged image size.

A web leg runs the same app's web build in headless Chromium with analogous
navigation-to-first-paint, frame-interval and input-to-frame metrics. On the
native leg a "frame" means a visible content change: the harness samples
the window and a smaller region around clicks. It records each pixel-hash
change. When X DAMAGE events are unavailable, the sampling interval limits
timing accuracy.

All measured processes run on private Xvfb displays with the desktop session
variables cleared, on the shared benchmark CPU. Each run has a fresh scratch
directory. Use --work to retain its packages and session logs.

Usage (from the repository root, through the managed project command service):

  python3 -B tests/benchmarks/gui/run.py --sessions 8 --output build/gui/report.json

  python3 -B tests/benchmarks/gui/run.py --check          # one native session and two web visits
"""

import argparse
from contextlib import contextmanager
import gzip
import hashlib
import json
import os
import platform
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
SCRATCH = os.path.join(ROOT, "build", "gui")


sys.path.insert(0, HERE)
from session import MEASURED_CPU, Session, Xvfb  # noqa: E402

sys.path.insert(0, os.path.dirname(HERE))
from page_inputs import changes, snapshot  # noqa: E402


def git(*args):
    return subprocess.check_output(["git", "-C", ROOT, *args], text=True).strip()


def reason(result):
    """Keep both ends of a failed command's output: the error usually opens
    stderr while long tool echoes close it."""
    text = (result.stderr or result.stdout or "").strip()
    if len(text) <= 1600:
        return text
    omitted = len(text) - 1600
    return f"{text[:800]}\n…[{omitted} characters omitted]…\n{text[-800:]}"



# --------------------------------------------------------------- packages ---

@contextmanager
def workspace(destination):
    if destination:
        path = os.path.abspath(destination)
        os.makedirs(path)
        yield path
    else:
        with tempfile.TemporaryDirectory(prefix="zx-gui-") as path:
            yield path


def file_digest(path):
    with open(path, "rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def check_build_inputs(before, built, output):
    built["changed"] = changes(before, built)
    with output.open("x") as stream:
        json.dump(built, stream, indent=2)
        stream.write("\n")
    if built["changed"]:
        raise ValueError("GUI inputs changed during packaging: " + ", ".join(built["changed"][:30]))


def launch_inputs(builds):
    hashes = {}
    for variant, build in builds.items():
        if build.get("reason") or build["returncode"] != 0:
            continue
        if variant == "web":
            directory = Path(build["directory"])
            # A project build can also contain unrelated native files.
            paths = [directory / name for name in build["files"]]
        else:
            directory = Path(build["package"]["directory"])
            paths = [p for p in directory.rglob("*") if p.is_file()]
        hashes[variant] = {str(p.relative_to(directory)): file_digest(p) for p in sorted(paths)}
    return hashes


def package_native(app, variant, chain, image, work):
    """Package one image the way distribution does: runner, native module
    providers and a launch configuration in one scratch folder.  Sessions
    then launch with --config so apps that use module C (mesh, websocket,
    storage, ...) load exactly the providers `ziran run` would provide.
    The AOT program is dropped from the configuration so measured sessions
    run the same interpreter mode a daily `ziran run` uses; the compiler
    still emits it as part of packaging."""
    directory = os.path.join(work, "packages", f"{app['id']}-{variant}")
    started = time.monotonic()
    source = os.path.normpath(os.path.join(ROOT, app["source"]))
    result = subprocess.run(
        [chain["ziran"], "package", image, "--sdk-from", source,
         "-o", directory],
        cwd=os.path.normpath(os.path.join(ROOT, app["cwd"])),
        capture_output=True, text=True, timeout=3600)
    record = {"directory": directory,
              "seconds": round(time.monotonic() - started, 3),
              "returncode": result.returncode}
    if result.returncode != 0:
        record["reason"] = reason(result)
        return record
    config_path = os.path.join(directory, "launch.json")
    if not os.path.exists(config_path):
        record["reason"] = "package produced no launch.json"
        return record
    with open(config_path) as handle:
        config = json.load(handle)
    packaged = Path(directory) / config["image"]
    runner = Path(directory) / "ziran-ui"
    if not packaged.is_file() or file_digest(packaged) != file_digest(image):
        record["reason"] = "Packaged ZX image differs from compiler output"
        return record
    if not runner.is_file() or file_digest(runner) != chain["host_sha256"]:
        record["reason"] = "Packaged UI runner differs from the measured host"
        return record
    config.pop("aot", None)
    with open(config_path, "w") as handle:
        json.dump(config, handle)
    record["libraries"] = sorted({lib["name"] for lib in config.get("libraries", [])
                                  if lib.get("name")})
    record["launch"] = {
        "runner": os.path.join(directory, "ziran-ui"),
        "config": config_path,
    }
    return record


def toolchain(variant, root):
    """The UI host binary and the build wrapper for a variant. Builds and
    packages go through the wrapper, which is untimed; sessions launch the
    packaged copy of the host directly so no launch rebuild check can leak
    into a timed run."""
    host = os.path.join(root, "build", "ziran-ui")
    ziran = os.path.join(root, "ziran")
    if not os.path.exists(host):
        raise SystemExit(f"{variant} UI host missing at {host}; build it first")
    if not os.path.exists(ziran):
        raise SystemExit(f"{variant} build wrapper missing at {ziran}")
    digest = hashlib.sha256(open(host, "rb").read()).hexdigest()
    return {"host": host, "ziran": ziran, "root": root, "host_sha256": digest}


def build_native(app, variant, work, chain):
    """Build one app's zx image with the variant's compiler.

    Single-file sources build with -o into the harness scratch; project
    folders refuse -o and write each entry into their own ignored build/
    folder, so the harness reads build/<app id>.zx from there.
    """
    source = os.path.normpath(os.path.join(ROOT, app["source"]))
    cwd = os.path.normpath(os.path.join(ROOT, app["cwd"]))
    started = time.monotonic()
    record = {"variant": variant}
    if app["source"] == ".":
        result = subprocess.run(
            [chain["ziran"], "build", "."],
            cwd=cwd, capture_output=True, text=True, timeout=3600)
        image = os.path.join(cwd, "build", f"{app['id']}.zx")
        if result.returncode != 0:
            record.update({"returncode": result.returncode,
                           "seconds": round(time.monotonic() - started, 3),
                           "reason": reason(result)})
            return record
        if not os.path.exists(image):
            record.update({"returncode": 0,
                           "seconds": round(time.monotonic() - started, 3),
                           "reason": f"project build produced no build/{app['id']}.zx"})
            return record
    else:
        image = os.path.join(work, "images", f"{app['id']}-{variant}.zx")
        os.makedirs(os.path.dirname(image), exist_ok=True)
        result = subprocess.run(
            [chain["ziran"], "build", source, "--target", "zx", "-o", image],
            cwd=cwd, capture_output=True, text=True, timeout=3600)
        if result.returncode != 0:
            record.update({"returncode": result.returncode,
                           "seconds": round(time.monotonic() - started, 3),
                           "reason": reason(result)})
            return record
    with open(image, "rb") as stream:
        if stream.read(4) != b"ZX01":
            record.update(returncode=1, reason="Compiler did not produce a ZX01 image")
            return record
    record.update({
        "image": image,
        "seconds": round(time.monotonic() - started, 3),
        "returncode": result.returncode,
        "bytes": os.path.getsize(image),
        "sha256": hashlib.sha256(open(image, "rb").read()).hexdigest(),
    })
    record["package"] = package_native(app, variant, chain, image, work)
    if record["package"].get("reason"):
        record["reason"] = record["package"]["reason"]
    else:
        record["launch"] = record["package"]["launch"]
    return record


def build_web(app, work):
    started = time.monotonic()
    chain = toolchain("current", ROOT)
    source = os.path.normpath(os.path.join(ROOT, app["source"]))
    cwd = os.path.normpath(os.path.join(ROOT, app["cwd"]))
    if app["source"] == ".":
        # Project folder: the web entry lands in the app's own ignored
        # build/ folder as index.html next to its .js/.wasm assets.
        result = subprocess.run(
            [chain["ziran"], "build", ".", "--target", "web"],
            cwd=cwd, capture_output=True, text=True, timeout=3600)
        directory = os.path.join(cwd, "build")
        entry = "index.html"
        record = {"directory": directory, "entry": entry,
                  "seconds": round(time.monotonic() - started, 3),
                  "returncode": result.returncode}
        if result.returncode != 0:
            record["reason"] = reason(result)
            return record
        if not os.path.exists(os.path.join(directory, entry)):
            record["reason"] = f"project web build produced no build/{entry}"
            return record
        files = {}
        for name in sorted(os.listdir(directory)):
            if name.endswith((".html", ".js", ".wasm", ".css", ".json")):
                path = os.path.join(directory, name)
                if os.path.isfile(path):
                    raw = open(path, "rb").read()
                    files[name] = {"bytes": len(raw),
                                   "gzip_bytes": len(gzip.compress(raw, 9))}
        record["files"] = files
        record["total_bytes"] = sum(f["bytes"] for f in files.values())
        return record
    directory = os.path.join(work, "web", app["id"])
    os.makedirs(directory)
    # -o without an extension: the builder derives <name>.html and the
    # matching .js/.wasm/.zx assets from it.
    target = os.path.join(directory, app["id"])
    result = subprocess.run(
        [chain["ziran"], "build", source, "--target", "web", "-o", target],
        cwd=cwd, capture_output=True, text=True, timeout=3600)
    entry = f"{app['id']}.html"
    record = {"directory": directory, "entry": entry,
              "seconds": round(time.monotonic() - started, 3),
              "returncode": result.returncode}
    if result.returncode != 0:
        record["reason"] = reason(result)
        return record
    if not os.path.exists(os.path.join(directory, entry)):
        record["reason"] = f"web build produced no {entry}"
        return record
    files = {}
    for name in sorted(os.listdir(directory)):
        path = os.path.join(directory, name)
        if os.path.isfile(path):
            raw = open(path, "rb").read()
            files[name] = {
                "bytes": len(raw),
                "gzip_bytes": len(gzip.compress(raw, 9)),
            }
    record["files"] = files
    record["total_bytes"] = sum(f["bytes"] for f in files.values())
    return record


# ---------------------------------------------------------------- scripts --

def _session_summary(session):
    cold = next((t for kind, t, _ in session.stamps if kind == "frame"), None)
    window_map = next((t for kind, t, _ in session.stamps if kind == "map"), None)
    return {
        "variant": session.variant,
        "cold_start_ms": round(cold * 1000, 3) if cold is not None else None,
        "window_map_ms": round(window_map * 1000, 3) if window_map is not None else None,
        "exit_status": session.exit_status,
        "peak_rss_kib": session.ru_maxrss_kib,
        "sampled_peak_rss_kib": session._peak_rss_kib,
        "frame_poll_ms": round(session._frame_poll_s * 1000, 2),
        "damage_reports": session._damage_count,
        "phases": session.phases,
        "failures": session.failures,
        "notes": session.notes,
        "click_latencies": getattr(session, "click_latencies", []),
        "typing_latencies": getattr(session, "typing_latencies", []),
        "scroll_latencies": getattr(session, "scroll_latencies", []),
        "_cpu_ticks": session.cpu_ticks,
    }


def script_counter(session):
    if session.wait_for_window(15) is None:
        session.fail("window", "the app window did not appear within 15 s")
        return
    session.settle(1.0)
    before = session.content_hash()
    first_click = None
    latencies = []
    for _ in range(8):
        t = session.click(36, 60)
        if first_click is None:
            first_click = t
        landed = session.wait_for_frame(t, 1.5)
        if landed is not None:
            latencies.append(round((landed - t) * 1000, 3))
        session.settle(0.3)
    after = session.content_hash()
    if first_click is not None:
        session.record_phase("clicks", first_click - 0.01, _now(session) + 0.01)
    if after is not None and before is not None and after == before:
        session.fail("counter-click", "the counter text did not change after clicks")
    session.click_latencies = latencies
    session.typing_latencies = []
    session.scroll_latencies = []


def script_forms(session):
    if session.wait_for_window(15) is None:
        session.fail("window", "the app window did not appear within 15 s")
        return
    session.settle(1.5)
    before = session.content_hash()
    # The cookbook opens on the account screen; the nav "Sign in" link sits
    # at (111, 26) and moves to the sign-in screen with its two fields.
    t = session.click(111, 26)
    landed = session.wait_for_frame(t, 1.5)
    session.click_latencies = []
    if landed is not None:
        session.click_latencies.append(round((landed - t) * 1000, 3))
    session.settle(0.4)
    screen = session.content_hash()
    if screen is not None and before is not None and screen == before:
        session.fail("forms-nav", "clicking the Sign in nav link changed no pixels")
    t = session.click(620, 376)
    landed = session.wait_for_frame(t, 1.5)
    if landed is not None:
        session.click_latencies.append(round((landed - t) * 1000, 3))
    session.settle(0.3)
    typed = session.type_text("gui", delay=0.12)
    session.settle(0.4)
    session.key("Tab")
    session.settle(0.3)
    typed.extend(session.type_text("benchmark", delay=0.12))
    session.settle(0.6)
    after = session.content_hash()
    session.record_phase("typing", typed[0][1] - 0.01 if typed else 0.0, _now(session) + 0.01)
    if after is not None and screen is not None and after == screen:
        session.fail("forms-typing", "no field content changed after typing")
    session.typing_latencies = [
        round(lat, 3) for char, t0 in typed
        for lat in [(_latency(session, t0))] if lat is not None
    ]
    session.scroll_latencies = []


def script_diary(session):
    if session.wait_for_window(25) is None:
        session.fail("window", "the app window did not appear within 25 s")
        return
    session.settle(2.5)
    width = session.window.width
    height = session.window.height
    # Each isolated profile starts on a blank page. Fill it before timing.
    session.click(width // 2, height // 2)
    for line in range(40):
        session.type_text(str(line), delay=0.09)
        session.key("Return")
        session.settle(0.09)
    session.settle(1.0)
    before = session.content_hash()
    scroll_start = _now(session)
    latencies = []
    scroll_count = 6
    for _ in range(scroll_count):
        t = _now(session)
        session.scroll(width // 2, height // 2, clicks=3, down=False)
        landed = session.wait_for_frame(t, 1.5)
        if landed is not None:
            latencies.append(round((landed - t) * 1000, 3))
    session.record_phase("scroll", scroll_start - 0.01, _now(session) + 0.01)
    after = session.content_hash()
    if before is None or after is None or after == before:
        session.fail("diary-scroll", "no pixel change after wheel scrolling")
    session.settle(0.5)
    before = after
    t = session.click(width // 2, height // 2)
    session.wait_for_frame(t, 1.0)
    text = "gui benchmark"
    typed = session.type_text(text, delay=0.1)
    session.settle(0.6)
    after = session.content_hash()
    session.record_phase("typing", typed[0][1] - 0.01 if typed else 0.0, _now(session) + 0.01)
    session.typing_latencies = [
        round(lat, 3) for char, t0 in typed
        for lat in [(_latency(session, t0))] if lat is not None
    ]
    if before is None or after is None or after == before:
        session.fail("diary-typing", "no pixel change after typing")
    session.click_latencies = []
    session.scroll_latencies = latencies
    if len(latencies) != scroll_count or len(session.typing_latencies) != len(text):
        session.fail("diary-input", f"got {len(latencies)}/{scroll_count} scroll and "
                     f"{len(session.typing_latencies)}/{len(text)} typing samples")


def script_practice(session):
    if session.wait_for_window(25) is None:
        session.fail("window", "the app window did not appear within 25 s")
        return
    session.settle(2.5)
    width = session.window.width
    height = session.window.height
    scroll_start = _now(session)
    latencies = []
    for _ in range(4):
        t = _now(session)
        session.scroll(width // 2, height // 2, clicks=3)
        landed = session.wait_for_frame(t, 1.5)
        if landed is not None:
            latencies.append(round((landed - t) * 1000, 3))
    session.record_phase("scroll", scroll_start - 0.01, _now(session) + 0.01)
    session.scroll_latencies = latencies
    session.click_latencies = []
    session.typing_latencies = []

    # Probe the card area for the Tai Chi lesson entry; verify by pixel change.
    before = session.content_hash()
    entered = False
    candidates = [(width // 2, y) for y in range(280, min(height - 60, 620), 60)]
    for x, y in candidates:
        t = session.click(x, y)
        landed = session.wait_for_frame(t, 1.2)
        session.settle(0.8)
        now_hash = session.content_hash()
        if now_hash is not None and before is not None and now_hash != before:
            entered = True
            break
    if not entered:
        session.fail("practice-lesson",
                     "no click in the card area opened a new scene; the Tai Chi "
                     "lesson entry may sit behind a different screen or unlock")
        return
    # Measure the lesson animation once the scene settles.
    session.settle(1.5)
    anim_start = _now(session)
    session.settle(4.0)
    record = session.record_phase("animation", anim_start - 0.01, _now(session) + 0.01)
    if record["frames"] < 10:
        session.fail("practice-animation",
                     f"only {record['frames']} frames arrived during the lesson scene")


def script_breeze(session):
    if session.wait_for_window(25) is None:
        session.fail("window", "the app window did not appear within 25 s")
        return
    session.settle(3.0)
    idle_start = _now(session)
    session.settle(2.0)
    record = session.record_phase("start-idle", idle_start - 0.01, _now(session) + 0.01)
    width = session.window.width
    height = session.window.height
    before = session.content_hash()
    t = _now(session)
    session.scroll(width // 2, height // 2, clicks=3)
    landed = session.wait_for_frame(t, 1.5)
    session.record_phase("scroll", t - 0.01, _now(session) + 0.01)
    after = session.content_hash()
    if landed is None:
        session.note("no frame followed wheel scrolling")
    elif after is not None and before is not None and after == before:
        session.note("scrolling left the pixels unchanged; the start screen may not scroll")
    session.click_latencies = []
    session.typing_latencies = []
    session.scroll_latencies = [round((landed - t) * 1000, 3)] if landed else []


def _corner_dimmed(session, size=40):
    """The dialog backdrop dims the whole window; sample the top-left corner
    so the detection cannot confuse an in-page content change with the modal."""
    from Xlib import X  # noqa: PLC0415
    import hashlib  # noqa: PLC0415
    win = session.window
    if win is None:
        return None
    image = win.window.get_image(0, 0, size, size, X.ZPixmap, 0xffffffff)
    return hashlib.sha256(image.data).hexdigest()


def _scroll_to_bottom(session, width, height):
    before = session.content_hash()
    stationary = 0
    while stationary < 3:
        session.scroll(width // 2, height // 2, clicks=3)
        session.settle(0.12)
        after = session.content_hash()
        stationary = stationary + 1 if after is not None and after == before else 0
        before = after


def script_mui(session):
    if session.wait_for_window(15) is None:
        session.fail("window", "the app window did not appear within 15 s")
        return
    session.settle(1.5)
    width = session.window.width
    height = session.window.height
    before = session.content_hash()
    scroll_start = _now(session)
    latencies = []
    stationary = 0
    while stationary < 3:
        t = _now(session)
        session.scroll(width // 2, height // 2, clicks=3)
        landed = session.wait_for_frame(t, 1.5)
        if landed is not None:
            latencies.append(round((landed - t) * 1000, 3))
        session.settle(0.15)
        after = session.content_hash()
        stationary = stationary + 1 if after is not None and after == before else 0
        before = after
        if len(latencies) >= 12:
            break
    session.record_phase("scroll", scroll_start - 0.01, _now(session) + 0.01)
    if not latencies:
        session.fail("mui-scroll", "no pixel change after wheel scrolling")
    session.scroll_latencies = latencies
    session.click_latencies = []
    session.typing_latencies = []
    # The Dialog section sits at the page bottom. Chase the scroll bottom as
    # probes expand accordions, detect the open modal by the dimmed backdrop,
    # and toggle it through Escape and its Cancel button.
    baseline_corner = _corner_dimmed(session)
    opened_at = None
    for y in range(height - 60, int(height * 0.3), -60):
        _scroll_to_bottom(session, width, height)
        t = session.click(90, y)
        landed = session.wait_for_frame(t, 1.2)
        session.settle(0.45)
        if landed is not None:
            session.click_latencies.append(round((landed - t) * 1000, 3))
        if _corner_dimmed(session) not in (None, baseline_corner):
            opened_at = y
            break
    if opened_at is None:
        session.fail("mui-dialog", "no probe click opened the showcase dialog")
        return
    session.settle(0.5)
    t = session.key("Escape")
    landed = session.wait_for_frame(t, 1.2)
    session.settle(0.45)
    if landed is not None:
        session.click_latencies.append(round((landed - t) * 1000, 3))
    if _corner_dimmed(session) in (None, baseline_corner):
        session.note("escape closed the dialog")
    else:
        session.note("escape did not close the dialog; closing by cancel probe")
        _scroll_to_bottom(session, width, height)
    # Reopen through the same button, then close through the footer Cancel.
    reopened = False
    for y in (opened_at, opened_at - 60, opened_at + 60):
        _scroll_to_bottom(session, width, height)
        t = session.click(90, y)
        landed = session.wait_for_frame(t, 1.2)
        session.settle(0.45)
        if landed is not None:
            session.click_latencies.append(round((landed - t) * 1000, 3))
        if _corner_dimmed(session) not in (None, baseline_corner):
            reopened = True
            break
    if not reopened:
        session.fail("mui-dialog", "the showcase dialog did not reopen")
        return
    session.settle(0.5)
    cancelled = False
    for x, y in ((width // 2 + 89, height // 2 + 51), (width // 2 + 178, height // 2 + 51),
                 (width // 2 - 80, height // 2 + 80)):
        t = session.click(x, y)
        landed = session.wait_for_frame(t, 1.2)
        session.settle(0.45)
        if landed is not None:
            session.click_latencies.append(round((landed - t) * 1000, 3))
        if _corner_dimmed(session) in (None, baseline_corner):
            cancelled = True
            break
    if not cancelled:
        session.note("no cancel probe closed the dialog; leaving it open")
        session.key("Escape")
        session.settle(0.3)


SCRIPTS = {
    "counter": script_counter,
    "forms": script_forms,
    "mui": script_mui,
    "diary": script_diary,
    "practice": script_practice,
    "breeze": script_breeze,
}


def _now(session):
    return time.monotonic() - session.t_launch


def _latency(session, input_t):
    landed = session.frame_after(input_t)
    return None if landed is None else (landed - input_t) * 1000


# ---------------------------------------------------------------- session --

def run_native_session(app, variant, launch, work, seq):
    log_path = os.path.join(work, "logs", f"{app['id']}-{variant}-{seq}.log")
    display_index = Xvfb.free_index()
    session = Session(app, variant,
                      [launch["runner"], "--config", launch["config"]],
                      display_index, log_path)
    session.run(SCRIPTS[app["script"]])
    summary = _session_summary(session)
    summary["log"] = log_path
    return summary


# ------------------------------------------------------------- aggregate ---

def _percentile(values, fraction):
    if not values:
        return None
    ordered = sorted(values)
    index = min(len(ordered) - 1, max(0, round(fraction * (len(ordered) - 1))))
    return ordered[index]


def _frame_stats(summaries):
    intervals = []
    for summary in summaries:
        for phase in summary["phases"]:
            intervals.extend(phase["interval_ms"])
    if not intervals:
        return None
    return {
        "count": len(intervals),
        "p50_ms": round(_percentile(intervals, 0.50), 3),
        "p90_ms": round(_percentile(intervals, 0.90), 3),
        "p99_ms": round(_percentile(intervals, 0.99), 3),
    }


def _phase_stats(summaries, name):
    intervals = []
    for summary in summaries:
        for phase in summary["phases"]:
            if phase["name"] == name:
                intervals.extend(phase["interval_ms"])
    if not intervals:
        return None
    return {
        "frames": len(intervals),
        "p50_ms": round(_percentile(intervals, 0.50), 3),
        "p90_ms": round(_percentile(intervals, 0.90), 3),
        "p99_ms": round(_percentile(intervals, 0.99), 3),
    }


def _cpu_ms_per_frame(summaries):
    """CPU burned inside measured phases divided by frames measured there."""
    total_jiffies = 0
    total_frames = 0
    for summary in summaries:
        ticks = summary.get("_cpu_ticks", [])
        if not ticks:
            continue
        for phase in summary["phases"]:
            start, end = phase["start_s"], phase["end_s"]
            if phase["frames"] == 0:
                continue
            first = next((j for t, j in ticks if t >= start), None)
            last = next((j for t, j in reversed(ticks) if t <= end), None)
            if first is None or last is None or last < first:
                continue
            total_jiffies += last - first
            total_frames += phase["frames"]
    if total_frames == 0:
        return None
    jiffies_per_second = os.sysconf("SC_CLK_TCK")
    return round(total_jiffies / jiffies_per_second * 1000 / total_frames, 4)


def aggregate_variant(app_id, variant, summaries):
    cold = [s["cold_start_ms"] for s in summaries if s["cold_start_ms"] is not None]
    clicks = [v for s in summaries for v in s["click_latencies"]]
    typing = [v for s in summaries for v in s["typing_latencies"]]
    scrolls = [v for s in summaries for v in s["scroll_latencies"]]
    # wait4 usually loses the race with poll() after terminate, leaving
    # ru_maxrss zero; the /proc sampler is the reliable source then.
    rss = [max(s["peak_rss_kib"], s["sampled_peak_rss_kib"]) for s in summaries]
    result = {
        "sessions": len(summaries),
        "cold_start_ms": {
            "samples": [round(v, 3) for v in cold],
            "median": round(statistics.median(cold), 3) if cold else None,
        },
        "click_latency_ms": round(statistics.median(clicks), 3) if clicks else None,
        "typing_latency_ms": round(statistics.median(typing), 3) if typing else None,
        "scroll_latency_ms": round(statistics.median(scrolls), 3) if scrolls else None,
        "frames": _frame_stats(summaries),
        "cpu_ms_per_frame": _cpu_ms_per_frame(summaries),
        "peak_rss_kib": round(statistics.median(rss), 1) if rss else None,
        "peak_rss_max_kib": round(max(rss), 1) if rss else None,
    }
    for phase_name in ("scroll", "typing", "animation", "start-idle"):
        stats = _phase_stats(summaries, phase_name)
        if stats is not None:
            result[f"{phase_name}_frames"] = stats
    return result


# ------------------------------------------------------------------ main ---

def web_failure(result, expected):
    failed = result["failed_visits"]
    measured = result["visits"]
    if failed or measured != expected:
        reason = f"{measured}/{expected} measured visits, {failed} failed including warmups"
        if result.get("errors"):
            reason += ": " + result["errors"][0]
        return reason
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apps", default="", help="comma-separated app ids")
    parser.add_argument("--sessions", type=int, default=8)
    parser.add_argument("--variants", default="current,web",
                        help="comma-separated: current,baseline,web")
    parser.add_argument("--baseline-root", help="explicit ZX01 comparison SDK with Git provenance")
    parser.add_argument("--work", help="new directory in which to keep packages and session logs")
    parser.add_argument("--inputs", type=Path, help="GUI page_inputs.py manifest taken before building")
    parser.add_argument("--output", default=os.path.join(SCRATCH, "report.json"))
    parser.add_argument("--check", action="store_true",
                        help="one quick counter session, no baseline, no files")
    parser.add_argument("--print", action="store_true", help="print the summary table")
    args = parser.parse_args()

    catalog = json.load(open(os.path.join(HERE, "apps.json")))
    apps = catalog["apps"]
    if args.apps:
        wanted = set(args.apps.split(","))
        unknown = wanted - {app["id"] for app in apps}
        if unknown:
            parser.error("unknown GUI apps: " + ", ".join(sorted(unknown)))
        apps = [app for app in apps if app["id"] in wanted]
    variants = args.variants.split(",") if not args.check else ["current", "web"]
    unknown = set(variants) - {"current", "baseline", "web"}
    if unknown:
        parser.error("unknown GUI variants: " + ", ".join(sorted(unknown)))
    if args.check:
        apps = apps[:1]
    if ("baseline" in variants) != bool(args.baseline_root):
        parser.error("select the baseline variant and --baseline-root together")
    chains = {}
    baseline_commit = None
    if "baseline" in variants:
        base = os.path.realpath(args.baseline_root)
        if base == os.path.realpath(ROOT) or not os.path.isdir(os.path.join(base, ".git")):
            parser.error("--baseline-root must identify a distinct SDK with Git provenance")
        baseline_commit = subprocess.check_output(
            ["git", "-C", base, "rev-parse", "--verify", "HEAD"], text=True).strip()
        if subprocess.check_output(["git", "-C", base, "status", "--porcelain"]):
            parser.error("the comparison SDK must have a clean working tree")
        chains["baseline"] = toolchain("baseline", base)
    if "current" in variants:
        chains["current"] = toolchain("current", ROOT)

    with workspace(args.work) as work:
        return capture(args, apps, variants, chains, baseline_commit, work)


def capture(args, apps, variants, chains, baseline_commit, work):
    os.makedirs(os.path.join(work, "images"), exist_ok=True)
    os.makedirs(os.path.join(work, "web"), exist_ok=True)
    os.makedirs(os.path.join(work, "logs"), exist_ok=True)

    report = {
        "schema": 1,
        "measured": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "machine": {
            "cpu": platform.processor() or "unknown",
            "model": open("/proc/cpuinfo").read().split("model name")[1].split("\n")[0].lstrip(": ").strip()
            if os.path.exists("/proc/cpuinfo") else "unknown",
            "kernel": platform.release(),
        },
        "measured_cpu": MEASURED_CPU,
        "current": {"commit": git("rev-parse", "HEAD")},
        "builds": {},
        "apps": {},
        "failures": [],
    }

    if "baseline" in variants:
        report["baseline"] = {"commit": baseline_commit}

    before = json.loads(args.inputs.read_bytes()) if args.inputs else None
    # Build everything first; a failed build records a failure and no timing.
    for app in apps:
        entry = {}
        if "current" in variants or args.check:
            entry["current"] = build_native(app, "current", work, chains["current"])
            if entry["current"].get("reason"):
                report["failures"].append(
                    {"app": app["id"], "step": f"build current", "reason": entry["current"]["reason"]})
        if "baseline" in variants:
            entry["baseline"] = build_native(app, "baseline", work, chains["baseline"])
            if entry["baseline"].get("reason"):
                report["failures"].append(
                    {"app": app["id"], "step": "build baseline", "reason": entry["baseline"]["reason"]})
        if "web" in variants:
            entry["web"] = build_web(app, work)
            if entry["web"].get("reason"):
                report["failures"].append(
                    {"app": app["id"], "step": "build web", "reason": entry["web"]["reason"]})
        report["builds"][app["id"]] = entry

    # Freeze the actual packaged binaries, providers, configuration and browser files.
    report["launch_sha256"] = {key: launch_inputs(entry) for key, entry in report["builds"].items()}
    if before is not None:
        check_build_inputs(before, snapshot("gui", None), Path(work) / "inputs-built.json")
    print("GUI builds complete, launch inputs hashed", flush=True)
    report["hosts"] = {}
    for variant, chain in chains.items():
        report["hosts"][variant] = {"path": chain["host"], "sha256": chain["host_sha256"]}
    timed = []
    for app in apps:
        app_entry = {"native": {}, "failures": []}
        builds = report["builds"][app["id"]]
        pair_variants = [v for v in ("current", "baseline") if v in variants and
                         builds.get(v, {}).get("returncode") == 0 and
                         builds[v].get("image") and builds[v].get("launch")]
        seq = 0
        pairs = 1 if args.check else max(1, args.sessions // max(1, len(pair_variants)))
        for pair in range(pairs):
            order = pair_variants if pair % 2 == 0 else list(reversed(pair_variants))
            for variant in order:
                summary = run_native_session(app, variant,
                                             builds[variant]["launch"],
                                             work, seq)
                seq += 1
                app_entry["failures"].extend(
                    {"step": summary_step["step"], "reason": summary_step["reason"],
                     "variant": variant, "session": len(app_entry["failures"]) + 1}
                    for summary_step in summary["failures"])
                timed.append((app["id"], variant, summary))
        if "web" in variants and not builds["web"].get("reason") and builds["web"]["returncode"] == 0:
            web_dir = builds["web"]["directory"]
            web_app = dict(app)
            web_app["web_entry"] = builds["web"].get("entry", f"{app['id']}.html")
            expected_visits = 2 if args.check else 10
            web_runs = subprocess.run(
                ["node", os.path.join(HERE, "web.mjs"), web_dir,
                 json.dumps(web_app), "--visits", str(expected_visits),
                 "--log", os.path.join(work, "logs", f"{app['id']}-web.log")],
                cwd=ROOT, capture_output=True, text=True, timeout=1800)
            if web_runs.returncode != 0:
                report["failures"].append(
                    {"app": app["id"], "step": "web leg",
                     "reason": (web_runs.stderr or web_runs.stdout or "").strip()[-2000:]})
            else:
                app_entry["web"] = json.loads(web_runs.stdout)
                reason = web_failure(app_entry["web"], expected_visits)
                if reason:
                    report["failures"].append(
                        {"app": app["id"], "step": "web visits", "reason": reason})
        report["apps"][app["id"]] = app_entry

    for key, entry in report["builds"].items():
        try:
            if launch_inputs(entry) != report["launch_sha256"][key]:
                raise ValueError("Launch inputs changed during sampling")
        except (OSError, ValueError) as error:
            report["failures"].append({"app": key, "step": "verify launch inputs", "reason": str(error)})

    if before is not None:
        # The browser harness is opened afresh for each app after packaging.
        harness = Path(HERE) / "web.mjs"
        if file_digest(harness) != before["files"][str(harness.relative_to(ROOT))]:
            raise ValueError("GUI browser harness changed during sampling")

    # Aggregate.
    by_key = {}
    for app_id, variant, summary in timed:
        by_key.setdefault((app_id, variant), []).append(summary)
    for app_id, app_entry in report["apps"].items():
        for variant in ("current", "baseline"):
            summaries = by_key.get((app_id, variant))
            if not summaries:
                continue
            app_entry["native"][variant] = aggregate_variant(app_id, variant, summaries)
            image = report["builds"][app_id].get(variant, {})
            app_entry["native"][variant]["image_bytes"] = image.get("bytes")
            app_entry["native"][variant]["image_sha256"] = image.get("sha256")
        if app_entry.get("web"):
            app_entry["web"]["image_bytes"] = report["builds"][app_id]["web"].get("total_bytes")

    if args.output:
        os.makedirs(os.path.dirname(os.path.abspath(args.output)), exist_ok=True)
        with open(args.output, "w") as handle:
            json.dump(report, handle, indent=2)
    if args.print or args.check:
        print(json.dumps(report, indent=2)[:8000])
    failures = report["failures"] + [
        {"app": app_id, "step": failure["step"], "reason": failure["reason"]}
        for app_id, entry in report["apps"].items() for failure in entry["failures"]
    ]
    visits = sum(entry.get("web", {}).get("visits", 0) for entry in report["apps"].values())
    print(f"native sessions: {len(timed)}, measured web visits: {visits}, failures: {len(failures)}")
    for failure in failures:
        print(f"  {failure.get('app')}: {failure.get('step')}: {failure.get('reason')[:200]}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
