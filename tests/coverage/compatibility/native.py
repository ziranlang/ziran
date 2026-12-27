"""Measure Linux, Windows and Android NDK behavior against pinned inventories."""

import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent


def linux():
    include = Path(os.environ.get("LINUX_UAPI", "/usr/include"))
    version = (include / "linux/version.h").read_text()
    release = ".".join(
        re.search(rf"^#define LINUX_VERSION_{field} (\d+)", version, re.M)[1]
        for field in ("MAJOR", "PATCHLEVEL", "SUBLEVEL")
    )
    groups = {}
    for abi in ["64", "32", "x32"]:
        source = (include / f"x86_64-linux-gnu/asm/unistd_{abi}.h").read_text()
        entries = re.findall(r"^#define __NR_(\w+)\s+(.+)$", source, re.M)
        groups[abi] = {f"{key}={value}" for key, value in entries}
    return release, groups


# Some installations also contain local application import libraries. These
# exact archives are outside the MinGW-w64 distribution. Keep their counts
# visible separately and still require the original complete SDK symbol hash.
APPLICATION_ARCHIVES = {
    'libEGL.a': 'bfe2c9d584e23039efcd208f1df89c970bdd30a6af2acb2797717aa7954fdb13',
    'libGLESv2.a': '07b16abda6854e5f8a0c2bdc10039dea2261b5df4d932439c851eb997ca1f20b',
    'libsqlite3.a': '9e742bebb2bbc7beeb1cd38dbe37662bfe8b1b60e5c3a50c9fec5a71e8d5be71',
}


def windows(application_imports=None):
    prefix = "x86_64-w64-mingw32-"
    kernel = Path(
        subprocess.check_output(
            [prefix + "gcc", "-print-file-name=libkernel32.a"], text=True
        ).strip()
    ).resolve()
    if not kernel.is_file():
        raise FileNotFoundError("Missing x86_64 MinGW-w64 import libraries")
    macros = subprocess.check_output(
        [prefix + "gcc", "-dM", "-E", "-include", "_mingw.h", "-"], input="", text=True
    )
    release = ".".join(
        re.search(rf"^#define __MINGW64_VERSION_{field} (\d+)", macros, re.M)[1]
        for field in ("MAJOR", "MINOR", "BUGFIX")
    )
    # Count DLL import names per archive, excluding linker thunks and static CRT code.
    libraries = sorted(kernel.parent.glob("lib*.a"))
    groups = {}
    for i in range(0, len(libraries), 24):
        data = subprocess.check_output(
            [prefix + "nm", "-A", "-g", "--defined-only", *libraries[i : i + 24]],
            text=True,
        )
        for line in data.splitlines():
            if " I __imp_" in line:
                name, symbol = line.split(" I __imp_", 1)
                groups.setdefault(Path(name.split(":", 1)[0]).name, set()).add(symbol)
    for name, digest in APPLICATION_ARCHIVES.items():
        if name in groups and sha256((kernel.parent / name).read_bytes()).hexdigest() == digest:
            entries = groups.pop(name)
            if application_imports is not None:
                application_imports[name] = dict(sha256=digest, symbols=len(entries))
    return release, groups


def ndk():
    release = "28.2.13676358"
    sdk = Path(os.environ.get("ANDROID_HOME", Path.home() / "Android/Sdk"))
    root = sdk / "ndk" / release
    meta = json.loads((root / "meta/system_libs.json").read_text())
    api = json.loads((root / "meta/platforms.json").read_text())["max"]
    tools = root / "toolchains/llvm/prebuilt/linux-x86_64"
    groups = {}
    for abi in (
        "aarch64-linux-android",
        "arm-linux-androideabi",
        "i686-linux-android",
        "x86_64-linux-android",
    ):
        for name, first in meta.items():
            if int(first) > api:
                continue
            lib = tools / f"sysroot/usr/lib/{abi}/{api}/{name}"
            data = subprocess.check_output(
                [
                    tools / "bin/llvm-nm",
                    "--dynamic",
                    "--defined-only",
                    "--extern-only",
                    "--format=just-symbols",
                    lib,
                ],
                text=True,
            )
            groups[f"{abi}/{name}"] = set(data.splitlines())
    return f"{release} API {api}", groups


RUNNERS = {"linux": linux, "windows": windows, "android-ndk": ndk}


def inventory(name, refresh=False, symbols=False):
    extra = {}
    version, groups = windows(extra) if name == 'windows' else RUNNERS[name]()
    if not groups or any(not members for members in groups.values()):
        raise ValueError(f"Empty {name} inventory")
    entries = sorted(
        f"{group}:{symbol}" for group, items in groups.items() for symbol in items
    )
    pin = {
        "version": version,
        "groups": len(groups),
        "total": len(entries),
        "sha256": sha256(("\n".join(entries) + "\n").encode()).hexdigest(),
    }
    path = HERE / f"{name}.json"
    if refresh:
        path.write_text(json.dumps(pin, indent=2) + "\n")
    elif pin != json.loads(path.read_text()):
        raise ValueError(
            f"{name} inventory changed. Review the installed toolchain and pin before refreshing."
        )
    report = {"name": name, **pin, "verified": 0, "missing": len(entries)}
    if extra:
        report['application_imports'] = extra
    if symbols:
        report["symbols"] = entries
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("suite", choices=RUNNERS)
    parser.add_argument("--json", action="store_true")
    parser.add_argument("--symbols", action="store_true")
    parser.add_argument("--refresh-pin", action="store_true")
    parser.add_argument("--inventory-only", action="store_true")
    parser.add_argument("--report", type=Path)
    probes = parser.add_mutually_exclusive_group()
    probes.add_argument('--records', action='store_true', help='Check DNS records and seeded generators')
    probes.add_argument('--io', action='store_true', help='Compare streams, option parsing and descriptor settings')
    probes.add_argument('--posix', action='store_true', help='Run the separate POSIX and libc probe')
    probes.add_argument('--extensions', action='store_true', help='Run the Bionic extension probe separately')
    parser.add_argument('--moto', action='store_true', help='Also run the static ARMv7 reference on the shared Moto')
    parser.add_argument('--windows-samples', type=int, default=0,
                        help='Time this many validated launches of each Windows probe executor')
    parser.add_argument("--linux-guest", action="store_true", help="Run all x86 ABIs in a diskless KVM guest")
    parser.add_argument("--generate-linux-table", action="store_true")
    args = parser.parse_args()
    if (args.moto or args.extensions or args.posix or args.io or args.records) and (
            args.suite != 'android-ndk' or args.inventory_only or args.refresh_pin):
        parser.error('--moto, --extensions, --posix, --io and --records require an Android NDK behavior run')
    if args.windows_samples and (args.windows_samples < 0 or args.suite != 'windows' or
                                 args.inventory_only or args.refresh_pin):
        parser.error('--windows-samples requires a Windows behavior run and a positive count')
    result = inventory(args.suite, args.refresh_pin, symbols=True)
    inventory_symbols = result.get('symbols')
    if args.generate_linux_table:
        if args.suite != 'linux':
            parser.error("--generate-linux-table requires linux")
        names = sorted({entry.split(':', 1)[1].split('=', 1)[0] for entry in result['symbols']})
        lines = ['/* Generated from the pinned Linux syscall inventory by native.py. */']
        for name in names:
            lines.extend([f'#ifdef __NR_{name}', f'ZX_LINUX_SYSCALL({name})', '#endif'])
        target = HERE.parents[2] / 'src/platform/posix/linux_syscalls.h'
        target.write_text('\n'.join(lines) + '\n')
    elif args.suite == 'linux' and not args.inventory_only and not args.refresh_pin:
        from linux_behavior import measure
        result = measure(result, guest=args.linux_guest)
    elif args.suite == 'android-ndk' and not args.inventory_only and not args.refresh_pin:
        from ndk_behavior import measure
        result = measure(result, moto=args.moto, extensions=args.extensions, posix=args.posix,
                         io=args.io, records=args.records)
    elif args.suite == 'windows' and not args.inventory_only and not args.refresh_pin:
        from windows_behavior import measure
        result = measure(result, samples=args.windows_samples)
    if args.symbols:
        result['symbols'] = inventory_symbols
    else:
        result.pop('symbols', None)
    if args.report:
        args.report.write_text(json.dumps(result, indent=2) + '\n')
    if args.json or args.symbols:
        print(json.dumps(result))
    else:
        print(
            f"{args.suite} {result['version']} — {result['total']} inventory entries, {result['verified']} behaviorally verified"
        )

    sys.exit(bool(result.get("failed")))
