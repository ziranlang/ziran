#!/usr/bin/env python3
"""Prove the ELF closure and glibc loader searches/loads are headless.

Run after a scheduled current-tree build. This tool never builds. Temporary
LD_DEBUG logs are removed after hashes and library evidence enter the receipt.
"""

import argparse
import ast
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import time

from remote import FORBIDDEN, ROOT, closure, digest, required_temp_root


def inspect_trace(paths):
    attempted = set()
    existing = set()
    providers = set()
    forbidden = []
    lines = searches = 0
    logs = []
    for path in paths:
        logs.append({"name": path.name, "sha256": digest(path), "bytes": path.stat().st_size})
        with path.open() as source:
            for line in source:
                lines += 1
                searches += "find library=" in line
                for value in re.findall(r"[^\s=\[\];,()]+", line):
                    name = Path(value).name
                    if FORBIDDEN.match(name):
                        forbidden.append(line.rstrip())
                    if name.startswith(("lib", "zx-", "ld-linux")) and re.search(r"\.so(?:\.|$)", name):
                        attempted.add(value)
                        candidate = Path(value)
                        if not candidate.is_absolute():
                            candidate = ROOT / candidate
                        if candidate.is_file():
                            existing.add(candidate.resolve())
                        if name.startswith("zx-"):
                            providers.add(name)
    return {"logs": logs, "lines": lines, "library_searches": searches,
            "attempted_libraries": sorted(attempted),
            "provider_names": sorted(providers), "forbidden_attempts": forbidden}, existing


def inspect_syscalls(path):
    forbidden, attempts, existing = [], set(), set()
    calls = 0
    with path.open() as source:
        for line in source:
            if not re.search(r"\b(openat|open|execve)\(", line):
                continue
            calls += 1
            for literal in re.findall(r'"(?:[^"\\]|\\.)*"', line):
                value = ast.literal_eval(literal)
                name = Path(value).name
                if FORBIDDEN.match(name):
                    forbidden.append(line.rstrip())
                if name.startswith(("lib", "zx-", "ld-linux")) and re.search(r"\.so(?:\.|$)", name):
                    attempts.add(value)
                    candidate = Path(value)
                    if not candidate.is_absolute():
                        candidate = ROOT / candidate
                    if candidate.is_file():
                        existing.add(candidate.resolve())
    return {"sha256": digest(path), "bytes": path.stat().st_size, "syscalls": calls,
            "attempted_libraries": sorted(attempts), "forbidden_attempts": forbidden}, existing


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runner", type=Path, default=ROOT / "build/ziran-run")
    parser.add_argument("--console-image", type=Path, default=ROOT / "build/headless-console.zx")
    parser.add_argument("--data-image", type=Path, default=ROOT / "build/headless-data.zx")
    parser.add_argument("--output", type=Path,
                        default=ROOT / "tests/benchmarks/platform-runners/headless-trace.json")
    args = parser.parse_args()
    args.output = args.output.resolve()
    assert args.output.parent == ROOT / "tests/benchmarks/platform-runners"
    runner = args.runner.resolve()
    profiles = []
    report = {"measured": time.strftime("%Y-%m-%dT%H:%M:%S%z"), "passed": False,
              "method": "recursive ELF NEEDED plus strace openat/open/execve and glibc LD_DEBUG=libs,files",
              "assignment": "s169-platform-strace-installed-20261221",
              "host_rejections": {
                  "build": {"receipt": "headless-build-host.json", "status": "display libraries present"},
                  "mesh_vps": {"source": "coordinator s169-platform-headless-acceptance-method-20261221",
                               "status": "rejected; production, libX11.so.6 present, 666 MB free",
                               "independently_rechecked": False}},
              "runs": []}
    report["revision"] = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    report["source_revisions"] = {
        name: subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT / name, text=True).strip()
        for name in ("src/compiler", "zx-runtime", "spec/zx-spec")
    }
    compiler = ROOT / "src/compiler"
    drafts = subprocess.check_output(["git", "diff", "--name-only"], cwd=compiler, text=True).splitlines()
    report["uncommitted_shared_compiler_paths"] = {
        name: digest(compiler / name) for name in drafts if (compiler / name).is_file()
    }
    try:
        tracer = shutil.which("strace")
        assert tracer, "Required strace missing"
        temp_root = required_temp_root()
        targets = [runner, runner.parent / "zx-data.so", runner.parent / "ziran-compile"]
        assert os.access(targets[-1], os.X_OK), "Current compiler is not executable"
        # This order-only phony target only restores the compiler executable
        # bit; -q would otherwise always report stale even after a fresh make.
        fresh_command = ["make", "-q", "-o", "ziran-compiler-mode",
                         "BUILD_DIR=" + str(runner.parent), *map(str, targets)]
        fresh = subprocess.run(fresh_command,
                               cwd=ROOT, capture_output=True, text=True)
        report["freshness"] = {"command": fresh_command, "returncode": fresh.returncode,
                               "stdout": fresh.stdout, "stderr": fresh.stderr}
        assert fresh.returncode == 0, "Current-tree outputs stale: rebuild in the granted slot"
        report["inputs"] = {}
        for label, image, source in (
            ("console", args.console_image.resolve(), ROOT / "examples/hello-world/main.ts"),
            ("data", args.data_image.resolve(), ROOT / "tests/headless/data.ts"),
        ):
            assert image.stat().st_mtime_ns >= max(source.stat().st_mtime_ns, targets[-1].stat().st_mtime_ns), image
            report["inputs"][label] = {"image": str(image), "sha256": digest(image),
                                      "source": str(source.relative_to(ROOT)), "source_sha256": digest(source)}
        report["artifacts"] = {str(path): digest(path) for path in targets}
        report["dependencies"] = closure(targets[:2])
        env = {key: value for key, value in os.environ.items() if key not in
               ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS",
                "LD_PRELOAD", "LD_DEBUG", "LD_DEBUG_OUTPUT", "LD_LIBRARY_PATH", "ZIRAN_RUN_CONFIG", "ZIRAN_RUN_CONFIG_FD")}
        env["HARMONY_DESKTOP_RECOVERY"] = "0"
        dynamic = set()
        for label, image in (("console", args.console_image.resolve()), ("data", args.data_image.resolve())):
            results = {}
            for mode in ("normal", "traced"):
                # Separate profiles give the same clean inputs; each is reused
                # for a second process to check actual SQLite persistence.
                with tempfile.TemporaryDirectory(prefix="ziran-headless-data-", dir=temp_root) as data:
                    profiles.append(Path(data))
                    profile = dict(env, XDG_DATA_HOME=data)
                    samples = []
                    for index in (1, 2):
                        cmd = [str(runner), str(image)]
                        child_env = dict(profile)
                        if mode == "traced":
                            syscalls = Path(data)/f"syscalls-{index}"
                            cmd = [tracer, "-f", "-qq", "-s", "4096", "-e", "trace=openat,open,execve",
                                   "-o", str(syscalls), "-E", "LD_DEBUG=libs,files", "-E",
                                   "LD_DEBUG_OUTPUT=" + str(Path(data)/f"ld-{index}"), *cmd]
                        result = subprocess.run(cmd, cwd=ROOT, env=child_env, text=True,
                                                capture_output=True, timeout=30)
                        sample = {"mode": mode, "image": label, "process": index, "command": cmd,
                                  "returncode": result.returncode, "stdout": result.stdout, "stderr": result.stderr}
                        if mode == "traced":
                            sample["loader_environment"] = {"LD_DEBUG": "libs,files", "LD_DEBUG_OUTPUT": "$TMPDIR/ld"}
                        report["runs"].append(sample)
                        if mode == "traced":
                            logs = sorted(Path(data).glob(f"ld-{index}.*"))
                            sample["trace"], libraries = inspect_trace(logs)
                            dynamic.update(libraries)
                            sample["syscalls"], libraries = inspect_syscalls(syscalls)
                            dynamic.update(libraries)
                            assert sample["syscalls"]["syscalls"] > 0, "Empty syscall trace"
                            assert not sample["syscalls"]["forbidden_attempts"], sample["syscalls"]
                            assert sample["trace"]["library_searches"] > 0, "No glibc loader trace"
                            assert not sample["trace"]["forbidden_attempts"], sample["trace"]
                            if label == "data":
                                assert "zx-data.so" in sample["trace"]["provider_names"], "Data provider not opened"
                        assert result.returncode == 0, sample
                        expected = "Hello World\n" if label == "console" else f"{index}\n"
                        assert result.stdout == expected and not result.stderr, sample
                        samples.append(result.stdout)
                    if label == "data":
                        assert any(path.is_file() for path in (Path(data)/"ziran").rglob("*")), "No persistent provider data"
                    results[mode] = samples
            assert results["normal"] == results["traced"], results
        # Include every existing DSO observed in loader searches and loads,
        # not just the anticipated provider. Forbidden searches already fail.
        report["dynamic_dependencies"] = closure(dynamic)
        assert all(digest(Path(path)) == sha for path, sha in report["artifacts"].items()), "Build outputs changed during proof"
        assert all(digest(Path(item["image"])) == item["sha256"] for item in report["inputs"].values()), "Image changed during proof"
        report["passed"] = True
    except Exception as error:
        report["error"] = str(error)
        raise
    finally:
        report["temporary_profiles_and_logs_removed"] = all(not path.exists() for path in profiles)
        report["passed"] &= report["temporary_profiles_and_logs_removed"]
        if args.output.exists():
            previous = json.loads(args.output.read_text())
            report["prior_attempts"] = previous.pop("prior_attempts", []) + [previous]
        args.output.write_text(json.dumps(report, indent=2) + "\n")
        print(args.output, "PASS" if report["passed"] else "FAIL")


if __name__ == "__main__":
    main()
