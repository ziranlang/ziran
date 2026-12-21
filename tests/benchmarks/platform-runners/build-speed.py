#!/usr/bin/env python3
"""Stream build timings and process-memory samples into one benchmark journal."""
import argparse
from datetime import datetime, timezone
import fcntl
import hashlib
import json
import os
from pathlib import Path
import selectors
import stat
import subprocess
import sys
import time


def process_tree(pid):
    pending, seen, rss = [pid], set(), 0
    while pending:
        current = pending.pop()
        if current in seen:
            continue
        seen.add(current)
        root = Path('/proc') / str(current)
        try:
            rss += int((root / 'statm').read_text().split()[1]) * os.sysconf('SC_PAGE_SIZE')
            for task in (root / 'task').iterdir():
                pending.extend(map(int, (task / 'children').read_text().split()))
        except (FileNotFoundError, ProcessLookupError):
            pass
    return len(seen), rss


def source_identities(sources, journal):
    identities = []
    for source in sources:
        revision = subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip()
        digest = hashlib.sha256()
        excluded = (str(journal.resolve().relative_to(source.resolve()))
                    if journal.resolve().is_relative_to(source.resolve()) else None)
        command = ['git', '-C', str(source), 'diff', '--binary', 'HEAD']
        if excluded is not None:
            command.extend(['--', '.', ':(exclude,literal)' + excluded])
        with subprocess.Popen(command, stdout=subprocess.PIPE) as diff:
            for block in iter(lambda: diff.stdout.read(65536), b''):
                digest.update(block)
            if diff.wait():
                raise RuntimeError('cannot fingerprint source changes')
        identities.append(dict(path=str(source.resolve()), revision=revision,
                               excluded_journal=excluded,
                               tracked_diff_sha256=digest.hexdigest()))
    return identities


def input_identities(paths):
    identities = []
    for path in paths:
        digest = hashlib.sha256()
        with path.open('rb') as file:
            for block in iter(lambda: file.read(65536), b''):
                digest.update(block)
        identities.append(dict(path=str(path.resolve()), sha256=digest.hexdigest(), bytes=path.stat().st_size))
    return identities


def artifact_state(path):
    if not path.is_file():
        return None
    stat = path.stat()
    return dict(bytes=stat.st_size, mtime_ns=stat.st_mtime_ns,
                ctime_ns=stat.st_ctime_ns, inode=stat.st_ino, device=stat.st_dev)


def cache_identities(paths):
    snapshots = []

    def walk_error(error):
        raise error

    for path in paths:
        snapshot = dict(path=str(path.resolve()), exists=path.exists())
        if not snapshot['exists']:
            snapshots.append(snapshot)
            continue
        if not path.is_dir():
            raise ValueError('cache path must be a directory: ' + str(path))
        digest = hashlib.sha256()
        files = size = allocated = newest = 0
        suffixes = {}
        for directory, children, names in os.walk(path, onerror=walk_error):
            children.sort()
            for name in sorted(names):
                entry = Path(directory) / name
                metadata = entry.lstat()
                if not stat.S_ISREG(metadata.st_mode):
                    continue
                files += 1
                size += metadata.st_size
                allocated += metadata.st_blocks * 512
                newest = max(newest, metadata.st_mtime_ns)
                suffixes[entry.suffix] = suffixes.get(entry.suffix, 0) + 1
                digest.update(os.fsencode(entry.relative_to(path)) + b'\0')
        snapshot.update(files=files, bytes=size, allocated_bytes=allocated,
                        files_by_suffix=suffixes, names_sha256=digest.hexdigest(),
                        newest_mtime_ns=newest)
        snapshots.append(snapshot)
    return snapshots


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--label', required=True)
    parser.add_argument('--output', type=Path, default=Path(__file__).with_name('build-speed.jsonl'))
    parser.add_argument('--source', type=Path, action='append', default=[])
    parser.add_argument('--input', type=Path, action='append', default=[])
    parser.add_argument('--artifact', type=Path, action='append', default=[])
    parser.add_argument('--cache', type=Path, action='append', default=[])
    parser.add_argument('command', nargs=argparse.REMAINDER)
    args = parser.parse_args()
    command = args.command[1:] if args.command[:1] == ['--'] else args.command
    if not command:
        parser.error('a build command is required after --')
    membership = Path('/proc/self/cgroup').read_text().splitlines()
    unified = next((line[3:] for line in membership if line.startswith('0::')), None)
    group = Path('/sys/fs/cgroup') / unified.lstrip('/') if unified is not None else None
    memory_current = group / 'memory.current' if group is not None else None
    started = time.monotonic()
    with args.output.open('a') as journal:
        # Multiple tasks share this journal; do not interleave measurements.
        fcntl.flock(journal, fcntl.LOCK_EX | fcntl.LOCK_NB)

        def record(kind, **fields):
            journal.write(json.dumps(dict(label=args.label, event=kind,
                                          elapsed_seconds=time.monotonic() - started,
                                          **fields)) + '\n')
            journal.flush()

        identities = source_identities(args.source, args.output)
        inputs = input_identities(args.input)
        before_artifacts = [artifact_state(path) for path in args.artifact]
        before_caches = cache_identities(args.cache)
        started = time.monotonic()
        record('start', utc=datetime.now(timezone.utc).isoformat(), command=command, sources=identities, inputs=inputs,
               artifacts_before=before_artifacts, caches_before=before_caches,
               cwd=os.getcwd(), affinity=sorted(os.sched_getaffinity(0)),
               cgroup=str(group) if group is not None else None,
               environment={name: value for name, value in os.environ.items()
                            if name in {'ZIRAN_BUILD_JOBS', 'ZIRAN_ANDROID_JOBS',
                                        'ZIRAN_ANDROID_ABIS', 'ZIRAN_BUILD_TIMINGS',
                                        'ZIRAN_ANDROID_COMPRESSION', 'ZIRAN_ANDROID_OPTIMIZATION',
                                        'ZIRAN_ANDROID_EDITION', 'ZIRAN_ANDROID_EXECUTION',
                                        'ZIRAN_ANDROID_RUNNER', 'ZIRAN_ANDROID_PACKAGE',
                                        'ZIRAN_ANDROID_DEBUG_APP',
                                        'ZIRAN_ANDROID_MANIFEST', 'ZIRAN_ANDROID_VERSION_CODE',
                                        'ZIRAN_ANDROID_SIGNING', 'ZIRAN_ANDROID_APK',
                                        'ZIRAN_ANDROID_STARTUP_TIMING',
                                        'ZIRAN_ANDROID_FRAME_TIMING', 'ZIRAN_ANDROID_INPUT_TIMING',
                                        'MAKEFLAGS'}})
        peak_rss = peak_processes = 0
        peak_managed = None
        with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as child:
            with selectors.DefaultSelector() as selector:
                selector.register(child.stdout, selectors.EVENT_READ)
                last_sample = -1
                while selector.get_map():
                    now = time.monotonic() - started
                    if now - last_sample >= 0.5:
                        count, rss = process_tree(child.pid)
                        peak_rss, peak_processes = max(peak_rss, rss), max(peak_processes, count)
                        managed = int(memory_current.read_text()) if memory_current is not None and memory_current.is_file() else None
                        if managed is not None:
                            peak_managed = max(peak_managed or 0, managed)
                        record('memory', processes=count, aggregate_rss_bytes=rss, managed_memory_bytes=managed)
                        last_sample = now
                    for key, _ in selector.select(timeout=0.1):
                        chunk = os.read(key.fd, 65536)
                        if not chunk:
                            selector.unregister(key.fileobj)
                            continue
                        record('output', text=chunk.decode('utf-8', errors='replace'))
                        sys.stdout.buffer.write(chunk)
                        sys.stdout.buffer.flush()
            # wait4 attributes CPU time and the largest process RSS to this
            # build, excluding git/input inspection performed before it.
            _, wait_status, usage = os.wait4(child.pid, 0)
            status = os.waitstatus_to_exitcode(wait_status)
            child.returncode = status
        build_seconds = time.monotonic() - started
        artifacts = []
        for artifact, before_artifact in zip(args.artifact, before_artifacts):
            digest = hashlib.sha256()
            if artifact.is_file():
                with artifact.open('rb') as file:
                    for block in iter(lambda: file.read(65536), b''):
                        digest.update(block)
                state = artifact_state(artifact)
                artifacts.append(dict(path=str(artifact.resolve()), sha256=digest.hexdigest(),
                                      fresh=state != before_artifact, **state))
            else:
                artifacts.append(dict(path=str(artifact.resolve()), missing=True))
        after = source_identities(args.source, args.output)
        after_inputs = input_identities(args.input)
        valid = (status == 0 and identities == after and inputs == after_inputs
                 and all(artifact.get('fresh', False) for artifact in artifacts))
        record('finish', exit_code=status, wall_seconds=build_seconds, aggregate_rss_peak_bytes=peak_rss,
               managed_memory_peak_bytes=peak_managed,
               sources_after=after, sources_stable=identities == after,
               inputs_after=after_inputs, inputs_stable=inputs == after_inputs, measurement_valid=valid,
               caches_after=cache_identities(args.cache),
               peak_processes=peak_processes, user_seconds=usage.ru_utime,
               system_seconds=usage.ru_stime,
               largest_child_rss_kib=usage.ru_maxrss, artifacts=artifacts)
    return status if status else int(not valid)


if __name__ == '__main__':
    sys.exit(main())
