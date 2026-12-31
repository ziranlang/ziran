"""Check which suites use proposed edits or run one local suite with input checks."""
import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

if __package__:
    from . import site_coverage as site
else:
    import site_coverage as site


SUITES = ('css', 'html', 'react', 'javascript', 'typescript')


def inputs(snapshot):
    rows = snapshot['inputs']
    files = {row['path']: row['sha256'] for row in rows}
    if not files or len(files) != len(rows):
        raise ValueError('Missing or duplicate coverage inputs')
    return files


def overlaps(snapshot, paths):
    files = inputs(snapshot)
    return [p for p in paths if matches(files, p)]


def matches(files, path):
    return path in files or any(f.startswith(path + '/') for f in files)


def unique_fields(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError('Duplicate manifest field')
    return result


def read_manifest(path):
    """Use the actual inputs recorded at staging, without rebuilding the toolchain."""
    manifest = json.loads(path.read_text(), object_pairs_hook=unique_fields)
    if not isinstance(manifest, dict):
        raise ValueError('Expected a coverage capture or stage manifest')
    staged = 'capture' in manifest
    capture = manifest['capture'] if staged else manifest
    if (not isinstance(capture, dict) or not isinstance(capture.get('suite'), str)
            or not re.fullmatch(r'[a-z0-9_-]+', capture['suite'])
            or not isinstance(capture.get('commit'), str)
            or not re.fullmatch(r'[0-9a-f]{40}', capture['commit'])
            or not isinstance(capture.get('inputs'), list)):
        raise ValueError('Invalid coverage capture')
    for row in capture['inputs']:
        if (not isinstance(row, dict) or not isinstance(row.get('path'), str)
                or 'sha256' not in row
                or any(type(row.get(flag)) is not bool for flag in ('modified', 'tracked'))):
            raise ValueError('Invalid captured input or tracking flags')
    groups = {'capture': inputs(capture)}
    if staged:
        for group in ('additional', 'observation'):
            files = manifest.get(group)
            # Verification.prepare records only the difference between live
            # runtime inputs and the site capture in the additional group.
            if not isinstance(files, dict) or (group == 'observation' and not files):
                raise ValueError(f'Missing or invalid {group} inputs in stage manifest')
            groups[group] = files
    seen = {}
    for files in groups.values():
        for name, digest in files.items():
            item = Path(name)
            if (item.is_absolute() or not item.parts or '..' in item.parts or str(item) != name
                    or not isinstance(digest, str) or not re.fullmatch(r'[0-9a-f]{64}', digest)):
                raise ValueError(f'Invalid manifest input: {name!r}')
            if seen.setdefault(name, digest) != digest:
                raise ValueError(f'Conflicting digests for {name}')
    return capture, groups


def report_manifest(path, paths):
    capture, groups = read_manifest(path)
    print(capture['suite'], capture['commit'][:9], 'recorded inputs')
    changed = {r['path'] for r in capture['inputs'] if r['modified'] or not r['tracked']}
    for name in paths:
        hits = [group for group, files in groups.items() if matches(files, name)]
        print(f"  {name}: {', '.join(hits) or 'no recorded overlap'}")
        for item in sorted(changed):
            if matches({item}, name):
                print(f'    modified or untracked at capture: {item}')
    print('New directory members and changes to build rules require a fresh scope check.')


def changes(before, after):
    if before['suite'] != after['suite']:
        raise ValueError('Different coverage suites')
    old, new = inputs(before), inputs(after)
    return sorted(p for p in old.keys() | new.keys() if old.get(p) != new.get(p))


def measure(name, directory, *, full=False):
    # Local diagnostics can exercise uncommitted work. Keep both real revisions
    # and the runner's original report. Never promote these to integrated scores.
    command = ['node', 'tests/coverage/run.ts', name]
    if full:
        if name != 'javascript':
            raise ValueError('--full is only for JavaScript')
        # Both Test262 and API probes use the same upper bound.
        command += ['--limit', str(0xffffffff), '--seed', '262']
    directory = directory.resolve()
    if directory.is_relative_to(site.ROOT):
        raise ValueError('Choose a new output directory outside the SDK')
    directory.mkdir(parents=True, exist_ok=False)
    before = site.capture(name)
    inputs(before)
    (directory / 'before.json').write_text(json.dumps(before) + '\n')
    pending = directory / 'unverified.json'
    failure = None
    try:
        subprocess.run([*command, '--output', str(pending)], cwd=site.ROOT, check=True)
    except subprocess.CalledProcessError as error:
        failure = error
    try:
        after = site.capture(name)
        (directory / 'after.json').write_text(json.dumps(after) + '\n')
        changed = changes(before, after)
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        if failure is not None:
            raise failure from error
        raise
    if failure is not None:
        if changed:
            print(f'{name} inputs changed: ' + ', '.join(changed), file=sys.stderr)
        raise failure
    if changed:
        raise ValueError(f'{name} inputs changed: ' + ', '.join(changed))
    pending.rename(directory / 'diagnostic.json')
    print(f'{name}: unchanged inputs, local diagnostic only ({directory})')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(required=True, dest='command')
    impact = commands.add_parser('impact', help='List suites using existing files or directories')
    impact.add_argument('--manifest', type=Path, help='Inspect a saved capture or libGDX stage manifest')
    impact.add_argument('paths', nargs='+', help='SDK-relative paths')
    run = commands.add_parser('run', help='Measure one suite without locking other modules')
    run.add_argument('suite', choices=SUITES)
    run.add_argument('directory', type=Path)
    run.add_argument('--full', action='store_true', help='Select all eligible Test262 and JavaScript API cases')
    args = parser.parse_args()
    if args.command == 'run':
        measure(args.suite, args.directory, full=args.full)
        return
    paths = []
    for value in args.paths:
        path = Path(value)
        if path.is_absolute() or '..' in path.parts or not path.parts:
            parser.error(f'Expected an SDK-relative path: {value}')
        if not args.manifest and not (site.ROOT / path).exists():
            parser.error(f'Expected an existing SDK-relative path: {value}')
        paths.append(str(path))
    if args.manifest:
        try:
            report_manifest(args.manifest, paths)
        except (OSError, ValueError) as error:
            parser.error(f'Unknown input scope: {error}')
        return
    failed = False
    for name in SUITES:
        try:
            snapshot = site.capture(name)
            hits = overlaps(snapshot, paths)
            print(name, snapshot['commit'][:9], ', '.join(hits) or 'no captured overlap', flush=True)
        except (OSError, ValueError, subprocess.CalledProcessError) as error:
            failed = True
            print(f'{name}: unknown input scope: {error}', file=sys.stderr)
    if failed:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
