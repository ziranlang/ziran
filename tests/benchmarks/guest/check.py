"""Check pinned guest execution locally or on an ARMv7 Android device."""

import argparse
import hashlib
import os
from pathlib import Path
import re
import statistics
import subprocess


def run(*args):
    process = subprocess.run(args, capture_output=True, text=True, check=True, timeout=120)
    return process.stdout.strip()


def compiled_entries(log, stats):
    """Every native entry has one ordinary-root or owner/typed accounting row."""
    published = [int(n) for n in re.findall(r'^ZXGuest publish id=(\d+)\b', log, re.M)]
    sizes = {int(root): int(size) for root, size in re.findall(
        r'^ZXGuest publish id=(\d+)\b[^\n]*\bbodies=(\d+)\b', log, re.M)}
    ordinary_rows = [(int(i), int(n)) for i, n in re.findall(
        r'^ZXGuest retire id=(\d+) compiled=(\d+)$', log, re.M)]
    typed_rows = [(int(root), int(callee), int(n)) for root, callee, n in re.findall(
        r'^ZXGuest retire root=(\d+) typed_id=(\d+) compiled=(\d+)$', log, re.M)]
    assert sum(line.startswith('ZXGuest retire ') for line in log.splitlines()) == (
        len(ordinary_rows) + len(typed_rows)), 'Malformed retirement row'
    ordinary = dict(ordinary_rows)
    typed = {(root, callee): n for root, callee, n in typed_rows}
    assert len(published) == len(set(published)) == int(stats['published'])
    assert len(ordinary_rows) == len(ordinary) == len(published)
    assert set(ordinary) == set(published)
    assert set(sizes) == set(published), 'Missing snapshot body count'
    assert len(typed_rows) == len(typed), 'Duplicate typed counter'
    assert all(root in ordinary for root, _ in typed), 'Typed row has unpublished owner'
    # Every group snapshot includes its root, even when typed recursion is zero.
    assert all((root, root) in typed for root in ordinary), 'Missing typed root row'
    assert len({callee for _, callee in typed} | set(ordinary)) <= 4
    assert all(sum(owner == root for owner, _ in typed) == sizes[root]
               and 1 <= sizes[root] <= 4 for root in ordinary), 'Missing/extra typed group row'
    # A dependency independently published later has its own ordinary entries;
    # these differ from typed entries attributed to another root's mapping.
    total = sum(ordinary.values()) + sum(typed.values())
    assert total == int(stats['compiled']), (ordinary, typed, stats)
    return total


def measure(mode, result, digest):
    expected = ['0/17', '1/2813053435', '240/90009', '17/2813053427', '96/17377']
    assert result.stdout.splitlines() == expected
    log = result.stderr.split('ZXGuest close sha=')
    assert len(log) == 6 and 'publish ' not in log[0]
    totals = []
    for i, segment in enumerate(log[1:]):
        stats = dict(re.findall(r'(\w+)=(\d+)', segment.splitlines()[0]))
        assert segment.startswith(digest + ' ')
        assert int(stats['input']) == (i > 0)
        if i:
            before, after = log[i].split('ZXGuest input sha=')
            assert 'publish ' not in before and 'compiled=0' in after.splitlines()[0]
        if mode == 'portable' or i <= 1:
            assert stats['attempts'] == stats['published'] == stats['compiled'] == '0'
        assert int(stats['published']) <= int(stats['attempts']) <= 4
        compiled_entries(log[i], stats)
        if mode == 'adaptive' and i == 2:
            assert int(stats['compiled']) > 0 and int(stats['published']) > 0
            assert 0 < int(stats['ns']) <= 1_500_000_000
        totals.append(int(stats['portable']) + int(stats['compiled']))
    if mode == 'adaptive':
        assert 'cancelled by memory pressure' in result.stderr
    sample = re.search(r'actions=240 elapsed_ns=(\d+) rss_kib=(\d+)', result.stderr)
    return totals, int(sample[1]) / 1e6, int(sample[2])


def execute(mode, out, adb, remote, images, retirement=False):
    if remote:
        args = ' '.join(f'$PWD/{name} {digest}' for name, digest in images.items())
        if retirement:
            args = '--retirement ' + args
        command = [*adb, 'shell', f'cd {remote} && LD_LIBRARY_PATH=$PWD ./{mode} {args}']
        env = None
    else:
        command = [out / mode]
        if retirement:
            command.append('--retirement')
        for name, digest in images.items():
            command.extend([out / name, digest])
        env = dict(os.environ, LD_LIBRARY_PATH=str(out))
    result = subprocess.run(command, capture_output=True, text=True, env=env, timeout=120)
    print(result.stderr, end='', flush=True)
    result.check_returncode()
    assert 'compile failed' not in result.stderr and 'cannot start' not in result.stderr
    logs = result.stderr.split('ZXGuest close sha=')
    for i, segment in enumerate(logs[1:]):
        stats = dict(re.findall(r'(\w+)=(\d+)', segment.splitlines()[0]))
        compiled_entries(logs[i], stats)
    return result


def compare(args, out, adb, remote, images):
    modes = ['portable', 'adaptive']
    if args.replacement:
        for mode in modes:
            result = execute(mode, out, adb, remote, images)
            assert result.stdout.strip() == '12 replacements'
            assert re.findall(r'close sha=(\w+)', result.stderr) == list(images.values()) * 12
            assert result.stderr.count('input sha=') == 24
            if mode == 'adaptive':
                # Immediate replacement must race real hot work. Its new image
                # only has short, infrequent callbacks and must stay portable.
                attempts = [int(n) for n in re.findall(
                    r'close sha=\w+ .*?attempts=(\d+)', result.stderr)]
                assert len(attempts) == 24 and all(n <= 4 for n in attempts)
                assert any(attempts[::2])
                assert not any(attempts[1::2])
            print(mode, result.stdout.strip())
            probe = {'replacement.zx': images['replacement.zx']}
            result = execute(mode, out, adb, remote, probe, retirement=True)
            assert result.stdout.strip() == 'resumed once, discarded once'
            assert result.stderr.count('close sha=') == 2
            if mode == 'adaptive':
                assert result.stderr.count('published=1') == 2
                assert len(re.findall(r'retire id=\d+ compiled=1\b', result.stderr)) == 2
            print(mode, result.stdout.strip())
        return
    measurements = {mode: [] for mode in modes}
    expected = None
    for pair in range(args.pairs):
        for mode in reversed(modes) if pair % 2 else modes:
            print('pair', pair + 1, mode, flush=True)
            result = execute(mode, out, adb, remote, images)
            totals, ms, kib = measure(mode, result, images['counter.zx'])
            if expected is None:
                expected = totals
            assert expected == totals, (expected, totals)
            measurements[mode].append((ms, kib))
    print('entries', expected)
    for mode, samples in measurements.items():
        print(mode, '240 actions (ms, peak RSS KiB)', samples,
              'median ms', statistics.median(s[0] for s in samples))


def main():
    if not __debug__:
        raise RuntimeError('Checks require Python assertions')
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('out', type=Path)
    parser.add_argument('--serial', help='USB serial, checked against ro.serialno')
    test = parser.add_mutually_exclusive_group()
    test.add_argument('--pairs', type=int, default=1)
    test.add_argument('--replacement', action='store_true', help='exercise live replacement')
    args = parser.parse_args()
    assert args.pairs > 0
    out = args.out.resolve()
    files = [out / name for name in ('portable', 'adaptive', 'counter.zx')]
    if args.replacement:
        files.append(out / 'replacement.zx')
    files.extend(sorted(out.glob('*.so')))
    images = {}
    for f in files:
        with f.open('rb') as fp:
            digest = hashlib.file_digest(fp, 'sha256').hexdigest()
        print(f.name, digest)
        if f.suffix == '.zx':
            images[f.name] = digest
    remote = None
    adb = ['adb', '-s', args.serial]
    if args.serial:
        if run(*adb, 'shell', 'getprop ro.serialno') != args.serial:
            raise RuntimeError('Android serial mismatch')
        remote = run(*adb, 'shell', 'mktemp -d /data/local/tmp/zx01-guest-XXXXXXXX')
        if not re.fullmatch(r'/data/local/tmp/zx01-guest-[a-zA-Z0-9]{8}', remote):
            raise RuntimeError('Unexpected device temporary directory')
    try:
        if remote:
            run(*adb, 'push', *files, remote + '/')
            run(*adb, 'shell', f'cd {remote} && chmod 700 portable adaptive')
        compare(args, out, adb, remote, images)
    finally:
        if remote:
            run(*adb, 'shell', 'rm', '-rf', remote)


if __name__ == '__main__':
    main()
