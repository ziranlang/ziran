"""Freeze identities after coordinator-confirmed builds; does not build the SDK."""
import argparse
import json
from pathlib import Path
import shlex
import subprocess as sp

from run import ROOT, sha


def dependency_scan(command):
    words = shlex.split(command)
    output = words.index('-o')
    # Each separately compiled object needs its own preprocessing flags.
    return [words[0], '-MM', *(word for i, word in enumerate(words[1:], 1)
                             if i not in (output, output + 1) and word != '-c'
                             and not word.startswith(('-Wl,', '-L', '-l'))
                             and not word.endswith(('.o', '.a')))]


def core_recipes(plan):
    commands = {}
    for line in plan.splitlines():
        if '-o build/zx-core' in line:
            words = shlex.split(line)
            commands[words[words.index('-o') + 1]] = line
    link = commands['build/zx-core']
    objects = [word for word in shlex.split(link) if word.endswith('.o')]
    return [commands[name] for name in objects] + [link]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler-build-id', required=True)
    parser.add_argument('--core-build-id', required=True)
    parser.add_argument('--compiler-command', required=True,
                        help='Actual known command, or explicit description of missing invocation detail')
    parser.add_argument('--compiler-verification-id',
                        help='Separate stable-fingerprint functional gate; not a build receipt')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('Preserve existing receipt')
    compiler_dependencies = sp.check_output(
        ['make', '-s', '-j1', 'ziran-compiler-inputs'], cwd=ROOT, text=True)
    core_plan = sp.check_output(['make', '-n', '-B', '-j1', 'build/zx-core'],
                                cwd=ROOT, text=True)
    compiler_plan = sp.check_output(['make', '-n', '-B', '-j1', 'build/ziran-compile'],
                                    cwd=ROOT, text=True)
    recipes = core_recipes(core_plan)
    scans = [dependency_scan(recipe) for recipe in recipes]
    core_dependencies = [sp.check_output(scan, cwd=ROOT, text=True) for scan in scans]
    paths = set()
    for scope in ('src/compiler', 'src/zx', 'zx-runtime'):
        paths.update(p for p in (ROOT / scope).rglob('*')
                     if p.is_file() and p.suffix in ('.c', '.h', '.def'))
    for text in (compiler_dependencies, *core_dependencies):
        for token in shlex.split(text.replace('\\\n', ' ')):
            path = ROOT / token
            if path.is_file():
                paths.add(path.resolve())
    paths.update(ROOT / p for p in ('Makefile', 'tools/compiler-cache.py'))
    receipt = dict(
        provenance='Coordinator-confirmed successful build IDs; this script only freezes identity',
        build_commands=[args.compiler_command, 'make -j1 -B build/zx-core'],
        successful_desktop_run_ids=dict(known_compiler_build=args.compiler_build_id, core=args.core_build_id),
        compiler_verification_id=args.compiler_verification_id,
        current_core_recipe=recipes[-1],
        current_core_object_recipes=recipes[:-1],
        current_compiler_recipe=[line for line in compiler_plan.splitlines()
                                 if 'tools/compiler-cache.py ' in line],
        compiler_dependency_scan_command=['make', '-s', '-j1', 'ziran-compiler-inputs'],
        core_dependency_scan_commands=scans,
        source_sha256={str(p.relative_to(ROOT) if p.is_relative_to(ROOT) else p): sha(p)
                       for p in sorted(paths)},
        artifact_sha256={p: sha(ROOT / p) for p in
                         ('build/ziran-compile', 'build/zx-core')})
    with args.output.open('x') as stream:
        json.dump(receipt, stream, indent=2)
        stream.write('\n')
    print(f'{len(paths)} source/dependency identities frozen; no SDK builds run')


if __name__ == '__main__':
    main()
