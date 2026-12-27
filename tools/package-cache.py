#!/usr/bin/env python3
"""Preview Ziran cache allocation or retire old snapshots of one installed project.

Run without arguments for a read-only inventory. For a project-only preview use
--project PATH --budget BYTES. Review the stamps, pin any needed for offline
rollback with --keep STAMP, then repeat with --apply during an idle window.
The budget includes protected packages and may remain exceeded. Only complete
snapshot directories older than seven days are considered, oldest activity first.
No automatic compiler thresholds change. Counts use allocated file blocks,
excluding directory overhead, and describe the state before removal. Hard links
are counted per name and never eligible. Covered means in compiler scope, not
necessarily removable now. Recent file reads also protect data where recorded.
Use --keep for every offline rollback you need regardless of access times.
"""
import argparse
from collections import Counter
from contextlib import ExitStack
import fcntl
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import stat
import time

HASH = re.compile('[0-9a-f]{64}')
LAYOUT = b'modules/OWNER/NAME.zx-or-directory;cached-hosts-v2\n'
GRACE = 7 * 86400
# driver/cache_retention.h cache_flat, cache_project and cache_entry_name
FLAT = {
    'artifacts': r'[0-9a-f]{64}',
    'frontend': r'[0-9a-f]{64}\.(?:meta|cmeta|exe|zfc|zcc)',
    'objects': r'[0-9a-f]{64}\.zo',
    'native': r'(?:aot-)?[0-9a-f]{64}\.(?:so|so\.sha256|lock)',
}
PROJECT = {'compiler', 'zx2c', 'build', 'web-artifacts'}


def owned(st):
    return st.st_uid == os.getuid() and not st.st_mode & 0o022


def installed(project):
    lock = (project / 'ziran.lock').read_bytes()
    stamp = sha256(LAYOUT + lock).hexdigest()
    record = json.loads(lock)
    if (not isinstance(record, dict) or record.get('format') != 3 or not isinstance(record.get('packages'), dict)
            or (project / 'modules/.ziran-installed').read_bytes() != stamp.encode()):
        raise ValueError('lock and installed package stamp do not agree')
    return stamp


def measure(fd, device, depth=0, covered=False):
    """Never follow links. One unsafe entry protects the entire snapshot."""
    st = os.fstat(fd)
    size, newest, safe = 0, st.st_mtime_ns, owned(st)
    managed = 0
    with os.scandir(fd) as entries:
        for entry in entries:
            info = entry.stat(follow_symlinks=False)
            newest = max(newest, info.st_mtime_ns)
            counted = covered and owned(info) and not entry.name.startswith('.')
            if stat.S_ISDIR(info.st_mode):
                if info.st_dev != device or depth >= 64:
                    raise ValueError('nested filesystem or excessive cache depth')
                child = os.open(entry.name, os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=fd)
                try:
                    blocks, changed, ok, nested = measure(
                        child, device, depth + 1, counted and depth < 15)
                    managed += nested
                finally:
                    os.close(child)
                size += blocks
                newest = max(newest, changed)
                safe &= ok
            else:
                size += info.st_blocks * 512
                newest = max(newest, info.st_atime_ns)
                regular = stat.S_ISREG(info.st_mode) and info.st_nlink == 1
                safe &= regular and owned(info)
                if counted and regular:
                    managed += info.st_blocks * 512
    return size, newest, safe, managed


def scan(args, root, stack):
    totals = Counter(covered=0, protected=0, unmanaged=0, eligible=0)
    categories = Counter()
    candidates = []
    package_projects = Counter()
    cutoff = time.time_ns() - GRACE * 10**9

    def opened(name, parent=None, directory=True):
        flags = os.O_NOFOLLOW | (os.O_DIRECTORY if directory else os.O_NONBLOCK)
        fd = os.open(name, flags, dir_fd=parent)
        stack.callback(os.close, fd)
        st = os.fstat(fd)
        if not owned(st) or (not directory and (not stat.S_ISREG(st.st_mode) or st.st_nlink != 1)):
            raise ValueError(f'unsafe cache path: {name}')
        return fd

    def account(category, policy, size):
        categories[category] += size
        totals[policy] += size

    if root.parent.is_symlink():
        raise ValueError('unsafe cache home')
    base = opened(root)
    device = os.fstat(base).st_dev
    current = None
    if args.project:
        current = installed(args.project)
        key = sha256(os.fsencode(args.project)).hexdigest()
        project = opened(key, opened('projects', base))
        packages = opened('packages', project)
        if any(os.fstat(fd).st_dev != device for fd in (project, packages)):
            raise ValueError('cross-device project cache')
        active = opened(current, packages)
        if os.fstat(active).st_dev != device:
            raise ValueError('cross-device installed snapshot')

    def walk(fd, prefix=()):
        with os.scandir(fd) as entries:
            for entry in entries:
                name = entry.name
                path = prefix + (name,)
                st = entry.stat(follow_symlinks=False)
                directory = stat.S_ISDIR(st.st_mode)
                with ExitStack() as local:
                    if directory:
                        if st.st_dev != device:
                            raise ValueError('cross-device cache')
                        child = os.open(name, os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=fd)
                        local.callback(os.close, child)
                        if owned(st) and (path == ('projects',) or
                                          (prefix == ('projects',) and HASH.fullmatch(name)) or
                                          (not prefix and name in FLAT) or
                                          (len(path) == 3 and name == 'packages')):
                            walk(child, path)
                            continue
                        flat = len(path) == 2 and path[0] in FLAT
                        covered = owned(st) and ((len(path) == 3 and name in PROJECT) or
                                                 (flat and re.fullmatch(FLAT[path[0]], name)))
                        size, newest, safe, managed = measure(child, device, covered=covered)
                    else:
                        size = st.st_blocks * 512
                        safe = stat.S_ISREG(st.st_mode) and st.st_nlink == 1 and owned(st)
                    if len(path) == 4:
                        package_projects[path[1]] += size
                        policy = 'protected'
                        if (current and directory and safe and HASH.fullmatch(name)
                                and name != current and name not in args.keep and newest < cutoff):
                            candidates.append((newest, name, size, st.st_ino))
                            policy = 'eligible'
                        account('packages', policy, size)
                    elif len(path) == 3 and name in PROJECT and directory:
                        account(name, 'covered', managed)
                        account(name, 'unmanaged', size - managed)
                    elif len(path) == 2 and path[0] in FLAT:
                        if not directory:
                            covered = (safe and path[0] != 'artifacts' and
                                       re.fullmatch(FLAT[path[0]], name))
                            managed = size if covered else 0
                        account(path[0], 'covered', managed)
                        account(path[0], 'unmanaged', size - managed)
                    else:
                        account('other', 'unmanaged', size)

    if current:
        walk(packages, ('projects', key, 'packages'))
        if args.apply:
            # Scan before locking so inventory cannot stall other builds.
            # Match cache_begin and POSIX package_guard. Never wait behind a build.
            for fd in (opened('.retention.lock', base, False), opened(args.project)):
                fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    else:
        walk(base)
    selected = []
    removed = 0
    for newest, name, size, inode in sorted(candidates):
        if args.budget is None or categories['packages'] - removed <= args.budget:
            break
        if len(selected) >= args.max_snapshots or removed + size > args.max_bytes:
            break
        if args.apply:
            st = os.stat(name, dir_fd=packages, follow_symlinks=False)
            opened(current, packages)
            if (installed(args.project) != current or st.st_ino != inode or st.st_dev != device or
                    measure(opened(name, packages), device) != (size, newest, True, 0)):
                raise ValueError('project or snapshot changed during scan')
            shutil.rmtree(name, dir_fd=packages)
        selected.append({'stamp': name, 'bytes': size})
        removed += size
    return dict(policy_bytes=totals, category_bytes=categories, current=current,
                largest_package_projects=dict(package_projects.most_common(10)),
                selected=selected, selected_bytes=removed, applied=args.apply,
                remaining_package_bytes=categories['packages'] - removed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project', type=Path, help='limit scan to this project’s packages')
    parser.add_argument('--budget', type=int, help='target package bytes for this project')
    parser.add_argument('--keep', action='append', default=[], help='protect a rollback stamp')
    parser.add_argument('--max-bytes', type=int, default=1 << 30)
    parser.add_argument('--max-snapshots', type=int, default=4)
    parser.add_argument('--apply', action='store_true', help='delete the selected snapshots')
    args = parser.parse_args()
    if ((args.budget is not None and (not args.project or args.budget < 0)) or
            (args.apply and args.budget is None) or min(args.max_bytes, args.max_snapshots) < 1
            or any(not HASH.fullmatch(pin) for pin in args.keep)):
        parser.error('use --project and a nonnegative --budget to prune, positive limits and valid stamps')
    home = Path(os.getenv('XDG_CACHE_HOME') or '.')
    root = (home if home.is_absolute() else Path.home() / '.cache') / 'ziran'
    start = time.monotonic()
    try:
        if args.project:
            args.project = args.project.resolve(strict=True)
        with ExitStack() as stack:
            report = scan(args, root, stack)
    except (OSError, ValueError) as error:
        parser.exit(1, f'package maintenance stopped: {error}\n')
    report['elapsed_seconds'] = time.monotonic() - start
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
