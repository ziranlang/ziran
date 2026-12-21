#!/usr/bin/env python3
"""Audit a fresh headless runner and execute the same image on a bare SSH host.

No builds, installations or host configuration changes. All remote writes stay
in one temporary directory, removed even when execution fails.
"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tarfile
import time

ROOT = Path(__file__).resolve().parents[2]
FORBIDDEN = re.compile(
    r"^lib(?:X\w*|xcb[\w-]*|wayland[\w-]*|EGL|GL\w*|GLES\w*|"
    r"gtk[\w-]*|gdk[\w-]*|xkbcommon[\w-]*|input|evdev|SDL\w*|"
    r"vulkan[\w-]*|Qt[\w-]*|qt[\w-]*|wx[\w-]*|fltk[\w-]*|"
    r"cairo[\w-]*|pango[\w-]*|fontconfig|freetype|pixman[\w-]*|"
    r"drm[\w-]*|gbm|OpenGL|glapi)[.-]"
)
SSH = ["ssh", "-o", "BatchMode=yes", "-o", "IdentityAgent=none",
       "-o", "ControlPath=none"]

HOST_CHECK = r'''
import json, os, re, subprocess, sys
cache = subprocess.check_output(['/sbin/ldconfig', '-p'], text=True)
forbidden = re.compile(sys.argv[1])
matches = [line for line in cache.splitlines()
           if line.strip() and forbidden.match(line.split()[0])]
print(json.dumps(dict(host=os.uname().nodename, arch=os.uname().machine,
                     ldconfig=cache, display_library_matches=matches)))
'''


def run(args, **kwargs):
    return subprocess.run(args, check=True, capture_output=True, **kwargs)


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def required_temp_root():
    value = os.environ.get("TMPDIR")
    if not value or not Path(value).is_dir() or not os.access(value, os.W_OK):
        raise RuntimeError("TMPDIR must name an existing writable temporary directory")
    return Path(value)


def closure(roots):
    pending = list(roots)
    nodes = {}
    while pending:
        path = pending.pop().resolve()
        if str(path) in nodes:
            continue
        dynamic = run(["readelf", "-d", str(path)], text=True).stdout
        needed = re.findall(r"\(NEEDED\).*?\[(.*?)\]", dynamic)
        assert not any(FORBIDDEN.match(name) for name in needed), dynamic
        loaded = run(["ldd", str(path)], text=True).stdout
        assert "not found" not in loaded, loaded
        resolved = {}
        for line in loaded.splitlines():
            match = re.search(r"^\s*(\S+) => (/\S+)", line)
            if match:
                resolved[match[1]] = match[2]
            else:
                match = re.search(r"^\s*(/\S+) \(", line)
                if match:
                    resolved[Path(match[1]).name] = match[1]
        assert set(needed) <= resolved.keys(), (path, needed, loaded)
        nodes[str(path)] = {"sha256": digest(path), "needed": needed,
                            "readelf_dynamic": dynamic, "ldd": loaded,
                            "resolved": resolved}
        pending.extend(Path(name) for name in resolved.values())
    return nodes


REMOTE_CHECK = r'''
import hashlib, json, os, pathlib, re, subprocess, sys
root = pathlib.Path(sys.argv[1])
forbidden = re.compile(sys.argv[2])
cache = subprocess.check_output(['/sbin/ldconfig', '-p'], text=True)
matches = [line for line in cache.splitlines()
           if line.strip() and forbidden.match(line.split()[0])]
report = {'host': os.uname().nodename, 'arch': os.uname().machine,
          'display_library_matches': matches, 'ldconfig': cache,
          'artifacts': {}, 'runs': []}
try:
    assert not matches, matches
    for path in sorted(root.iterdir()):
        if path.is_file():
            with path.open('rb') as source:
                sha = hashlib.file_digest(source, 'sha256').hexdigest()
            item = {'sha256': sha}
            if path.name != 'image.zx':
                dynamic = subprocess.check_output(['readelf','-d',str(path)], text=True)
                needed = re.findall(r'\(NEEDED\).*?\[(.*?)\]', dynamic)
                assert not any(forbidden.match(name) for name in needed), needed
                item.update(needed=needed, readelf_dynamic=dynamic)
            report['artifacts'][path.name] = item
    env = dict(os.environ, XDG_DATA_HOME=str(root/'data'), HOME=str(root),
               LD_LIBRARY_PATH=str(root), HARMONY_DESKTOP_RECOVERY='0')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY',
                'DBUS_SESSION_BUS_ADDRESS', 'LD_PRELOAD'):
        env.pop(key, None)
    loaders = list(root.glob('ld-linux-*.so.*'))
    if len(loaders) != 1:
        raise RuntimeError('Expected exactly one bundled ld-linux ELF loader; found ' + str(len(loaders)))
    loader = loaders[0]
    for _ in range(2):
        command = [str(loader),'--library-path',str(root),str(root/'ziran-run'),str(root/'image.zx')]
        p = subprocess.run(command, cwd=root, env=env, capture_output=True, text=True, timeout=30)
        report['runs'].append(dict(command=command,returncode=p.returncode,stdout=p.stdout,stderr=p.stderr))
        assert p.returncode == 0, report['runs'][-1]
finally:
    print(json.dumps(report))
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="build-omega-admin")
    parser.add_argument("--runner", type=Path, default=ROOT / "build/ziran-run")
    parser.add_argument("--provider", type=Path, default=ROOT / "build/zx-data.so")
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--expected", default="Hello World\n")
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = {"measured": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
              "revision": run(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).stdout.strip(),
              "ssh_host": args.host, "passed": False, "remote_cleanup": False}
    remote = None
    try:
        # Reject an unsuitable host before building, copying or writing there.
        cmd = "python3 - " + shlex.quote(FORBIDDEN.pattern)
        preflight = run([*SSH, args.host, cmd], input=HOST_CHECK, text=True, timeout=30)
        report["host_preflight"] = json.loads(preflight.stdout)
        assert not report["host_preflight"]["display_library_matches"], (
            "Named host contains display/input libraries; no artifacts transferred")
        targets = [args.runner.resolve(), args.provider.resolve()]
        build = args.runner.resolve().parent
        fresh = subprocess.run(["make", "-q", "BUILD_DIR=" + str(build),
                                *map(str, targets)], cwd=ROOT, capture_output=True, text=True)
        report["freshness"] = {"returncode": fresh.returncode, "stdout": fresh.stdout, "stderr": fresh.stderr}
        assert fresh.returncode == 0, "Runner/provider stale: request a build slot"
        report["dependencies"] = closure(targets)
        files = {args.runner.name: args.runner.resolve(),
                 args.provider.name: args.provider.resolve(), "image.zx": args.image.resolve()}
        for node in report["dependencies"].values():
            for name, path in node["resolved"].items():
                if name in files:
                    assert files[name].resolve() == Path(path).resolve(), name
                files[name] = Path(path)
        report["files"] = {name: {"path": str(path), "sha256": digest(path)}
                           for name, path in files.items()}
        # Run without display variables; hello-world does not write app data.
        env = {key: value for key, value in os.environ.items() if key not in
               ("DISPLAY", "WAYLAND_DISPLAY", "XAUTHORITY", "DBUS_SESSION_BUS_ADDRESS", "LD_PRELOAD")}
        local = run([str(args.runner.resolve()), str(args.image.resolve())], cwd=ROOT,
                    env=env, text=True, timeout=30)
        report["omega"] = {"stdout": local.stdout, "stderr": local.stderr, "returncode": local.returncode}
        assert local.stdout == args.expected, repr(local.stdout)
        candidate = run([*SSH, args.host, 'mktemp -d "${TMPDIR:?TMPDIR must name the remote temporary directory}/ziran-headless.XXXXXXXX"'], text=True).stdout.strip()
        assert re.fullmatch(r"/[\w/.-]+/ziran-headless\.[A-Za-z0-9]+", candidate), candidate
        remote = candidate
        report["remote_directory"] = remote
        # Stream the bounded artifact set directly into SSH. No source tree,
        # compiler, display provider or persistent installation is transferred.
        proc = subprocess.Popen([*SSH, args.host, "tar -xf - -C " + shlex.quote(remote)], stdin=subprocess.PIPE)
        try:
            with tarfile.open(fileobj=proc.stdin, mode="w|", dereference=True) as archive:
                for name, path in files.items():
                    archive.add(path, arcname=name, recursive=False)
        finally:
            proc.stdin.close()
            assert proc.wait(timeout=60) == 0, "Artifact transfer failed"
        cmd = "python3 - " + shlex.quote(remote) + " " + shlex.quote(FORBIDDEN.pattern)
        result = subprocess.run([*SSH, args.host, cmd], input=REMOTE_CHECK,
                                text=True, capture_output=True, timeout=90)
        report["remote_returncode"] = result.returncode
        report["remote_stderr"] = result.stderr
        report["remote_stdout"] = result.stdout
        report["remote"] = json.loads(result.stdout)
        assert result.returncode == 0, result.stderr
        for name, item in report["files"].items():
            assert report["remote"]["artifacts"][name]["sha256"] == item["sha256"], name
        assert all(sample["stdout"] == local.stdout and sample["stderr"] == local.stderr
                   for sample in report["remote"]["runs"]), "Host output differs"
        report["passed"] = True
    except Exception as error:
        report["error"] = str(error)
        raise
    finally:
        if remote:
            cleanup = subprocess.run([*SSH, args.host, "rm -rf -- " + shlex.quote(remote) +
                                      " && test ! -e " + shlex.quote(remote)], capture_output=True, text=True)
            report["remote_cleanup"] = cleanup.returncode == 0
            report["passed"] &= report["remote_cleanup"]
        if args.output.exists():
            previous = json.loads(args.output.read_text())
            report["prior_attempts"] = previous.pop("prior_attempts", []) + [previous]
        args.output.write_text(json.dumps(report, indent=2) + "\n")
        print(args.output, "PASS" if report["passed"] else "FAIL")
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
