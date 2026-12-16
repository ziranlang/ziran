#!/usr/bin/env python3
"""Prepare the development-only ARMv7 LLVM C API bundle. See guest-llvm-android.md."""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

REPO = "https://packages.termux.dev/apt/termux-main/"
KEY = "https://raw.githubusercontent.com/termux/termux-packages/master/packages/termux-keyring/termux-autobuilds.gpg"
KEY_HASH = "21c385d5a30107453bd60582d64e2f6e5f5ce11e340ac05e57f943f9c0235420"
# SHA-256 from Termux stable/main binary-arm, including the common license texts.
PINS = {
    "libllvm": "7612dfb00b1662d9ef57efbe5059eb04594e99dc09ab11c42620b948971bfb97",
    "libc++": "5d4e4dfea77402c0b3ee05b6cb4c73108bb69cc149e2d3a73d4ec6ee6919fd16",
    "libffi": "c1a1bf4fc6e4bc1423f04cccc0d88d2b21d8f96b8b2669288caa3ac0a9a0e2db",
    "libiconv": "d0c21741ba47c89d8a86c23cf434376b116d4c0c27834cf35cbe4e35f7523132",
    "libxml2": "0b163b7b9b454a59454018c3fb39fa8d6af46249d44c82450217d9a0ec5e49c9",
    "zlib": "a04f6ce4f36749b49a7ee0432e6fe3f235bdde95ed53f6b9f86138d58fbdc816",
    "zstd": "e74a53b61dadc85844112b401c6999f79aa3d42b970f16dcdc1085c430076251",
    "termux-licenses": "a3265cd1cf7d04754f2fb683eaf5b21918263792fd714457127900c1d6d9bcd9",
}
LIBRARIES = {
    "libllvm": "libLLVM.so",
    "libc++": "libc++_shared.so",
    "libffi": "libffi.so",
    "libiconv": "libiconv.so",
    "libxml2": "libxml2.so.16",
    "zlib": "libz.so.1",
    "zstd": "libzstd.so.1",
}
APK_NAMES = {
    "libz.so.1": "libzxz.so",
    "libzstd.so.1": "libzxzstd.so",
    "libxml2.so.16": "libzxxml2.so",
}


def fetch(path, url, digest=None):
    def verify(file):
        with file.open("rb") as f:
            if digest and hashlib.file_digest(f, "sha256").hexdigest() != digest:
                raise SystemExit(f"SHA-256 mismatch for {path}")

    if path.exists():
        verify(path)
    else:
        with tempfile.TemporaryDirectory(dir=path.parent) as temp:
            download = Path(temp) / path.name
            subprocess.run(["curl", "-fsSL", "--proto", "=https", "-o", download, url], check=True)
            verify(download)
            download.rename(path)
    return path


def unpack(cache, work):
    key = fetch(cache / "termux-autobuilds.gpg", KEY, KEY_HASH)
    dist = REPO + "dists/stable/"
    signed = fetch(cache / "InRelease", dist + "InRelease")
    release = subprocess.check_output(
        ["gpgv", "--keyring", key, "--output", "-", signed], text=True
    )
    index = "main/binary-arm/Packages"
    match = re.search(rf"^ ([0-9a-f]{{64}}) +\d+ {index}$", release, re.MULTILINE)
    if not match:
        raise SystemExit("Missing signed ARM index digest")
    packages = fetch(cache / "Packages", dist + index, match[1])
    (cache / "debs").mkdir(exist_ok=True)
    versions = {}
    for block in packages.read_text().split("\n\n"):
        fields = dict(
            line.split(": ", 1)
            for line in block.splitlines()
            if ": " in line and not line.startswith(" ")
        )
        name = fields.get("Package")
        if name not in PINS or fields.get("SHA256") != PINS[name]:
            continue
        filename = fields["Filename"]
        deb = fetch(cache / "debs" / Path(filename).name, REPO + filename, PINS[name])
        subprocess.run(["dpkg-deb", "-x", deb, work], check=True)
        versions[name] = fields["Version"]
    missing = PINS.keys() - versions.keys()
    if missing:
        raise SystemExit(f"Pinned packages absent from signed index: {sorted(missing)}")
    return "".join(f"{name} {versions[name]}\n" for name in sorted(versions))


def readelf(flag, path):
    return subprocess.check_output(
        ["readelf", "-W", flag, path], text=True, env=dict(os.environ, LC_ALL="C")
    )


def stage_library(src, dst):
    # Keep all offsets, relocations and load segment alignment intact. Only edit
    # complete strings in .dynstr of the hash-pinned DSOs, never code or .rodata.
    header = readelf("-h", src)
    if not all(
        x in header for x in ("ELF32", "little endian", "ARM", "Version5 EABI, soft-float ABI")
    ):
        raise SystemExit(f"Unexpected ARM ABI in {src}")
    section = re.search(r"\.dynstr +STRTAB +\w+ +(\w+) +(\w+)", readelf("-S", src))
    if not section:
        raise SystemExit(f"Missing dynamic string table in {src}")
    offset, size = (int(x, 16) for x in section.groups())
    shutil.copyfile(src, dst)
    with dst.open("r+b") as f:
        f.seek(offset)
        table = f.read(size)
        changes = APK_NAMES.copy()
        for runpath in re.findall(r"\(RUNPATH\).*?\[(.*?)\]", readelf("-d", src)):
            changes[runpath] = "$ORIGIN"
        for old, new in changes.items():
            if len(new) > len(old):
                raise ValueError(new)
            table = table.replace(
                b"\0" + old.encode() + b"\0", b"\0" + new.encode().ljust(len(old), b"\0") + b"\0"
            )
        f.seek(offset)
        f.write(table)
    dynamic = readelf("-d", dst)
    if re.findall(r"\(SONAME\).*?\[(.*?)\]", dynamic) != [dst.name] or "com.termux" in dynamic:
        raise SystemExit(f"Unexpected dynamic section in {dst}")
    return set(re.findall(r"\(NEEDED\).*?\[(.*?)\]", dynamic))


def verify_exports(path):
    required = {
        "LLVMParseIRInContext",
        "LLVMLinkInMCJIT",
        "LLVMCreateMCJITCompilerForModule",
        "LLVMInitializeARMTarget",
        "LLVMInitializeARMTargetInfo",
        "LLVMInitializeARMTargetMC",
        "LLVMInitializeARMAsmPrinter",
        "LLVMInitializeARMAsmParser",
        "LLVMAddGlobalMapping",
        "LLVMGetFunctionAddress",
        "LLVMCreateSimpleMCJITMemoryManager",
        "LLVMRunPasses",
    }
    with subprocess.Popen(
        ["nm", "-D", "--defined-only", "--format=just-symbols", path],
        stdout=subprocess.PIPE,
        text=True,
    ) as nm:
        for line in nm.stdout:
            required.discard(line.rstrip().partition("@")[0])
        if nm.wait() or required:
            raise SystemExit(f"Cannot verify LLVM exports: {sorted(required)}")


def prepare(cache, work, out):
    versions = unpack(cache, work)
    usr = work / "data/data/com.termux/files/usr"
    for subdir in ("llvm-c", "llvm/Config"):
        shutil.copytree(usr / "include" / subdir, out / "include" / subdir)
    lib = out / "lib"
    lib.mkdir()
    needed = set()
    for soname in LIBRARIES.values():
        needed.update(stage_library(usr / "lib" / soname, lib / APK_NAMES.get(soname, soname)))
    external = needed - {p.name for p in lib.iterdir()}
    if external != {"libc.so", "libdl.so", "libm.so"}:
        raise SystemExit(f"Unexpected external dependencies: {external}")
    verify_exports(lib / "libLLVM.so")
    notices = out / "licenses"
    notices.mkdir()
    (notices / "versions.txt").write_text(versions)
    shutil.copyfile(Path(__file__).with_suffix(".md"), notices / "guest-llvm-android.md")
    for name in LIBRARIES:
        doc = usr / "share/doc" / name
        files = ["LICENSE.TXT"] if name == "libllvm" else ["copyright"]
        if name == "libiconv":
            files.append("copyright.1")
        for file in files:
            shutil.copyfile(doc / file, notices / f"{name}-{file}")
    for file, url, sha in [
        (
            "zstd-LICENSE",
            "https://raw.githubusercontent.com/facebook/zstd/v1.6.0/LICENSE",
            "7055266497633c9025b777c78eb7235af13922117480ed5c674677adc381c9d8",
        ),
        (
            "libcxx-LICENSE",
            "https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-21.1.8/libcxx/LICENSE.TXT",
            "539dd7aed86e8a4f12cbdd0e6c50c189c7d74847e4fecc64ce2c6ee3a01da38b",
        ),
    ]:
        shutil.copyfile(fetch(cache / file, url, sha), notices / file)
    print(versions, end="")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="destination for a new armeabi-v7a directory")
    parser.add_argument("--cache", type=Path, help="signed snapshot directory (default ROOT/cache)")
    args = parser.parse_args()
    root = args.root.resolve()
    cache = (args.cache or root / "cache").resolve()
    cache.mkdir(parents=True, exist_ok=True)
    root.mkdir(parents=True, exist_ok=True)
    target = root / "armeabi-v7a"
    if target.exists():
        raise SystemExit(f"Output already exists: {target}")
    with tempfile.TemporaryDirectory(dir=root) as temp:
        out = Path(temp) / "bundle"
        prepare(cache, Path(temp) / "extracted", out)
        out.rename(target)
    print(target)


if __name__ == "__main__":
    main()
