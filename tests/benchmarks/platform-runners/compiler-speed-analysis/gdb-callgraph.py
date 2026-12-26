"""Unscored GDB call-path counts on a known fixture or frozen Ziran compiler."""
import argparse
from collections import Counter
import ctypes
import signal
import hashlib
import json
import os
from pathlib import Path
import resource
import shutil
import subprocess as sp
import tempfile
import sys
import threading

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
BIN = ROOT / 'build/ziran-compile'
SHA = '255edc5d96d521f9cc162d23ba2d8a54cd8f526786655e3ed7fe7cea2e0972fb'
AGENT = HERE / 'gdb-callgraph-agent.py'
FIXTURE = HERE / 'gdb-callgraph-fixture.c'


def digest(path):
    with open(path, 'rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def validate(graph, binary):
    if 'error' in graph:
        raise RuntimeError(graph)
    if graph['executable_sha256'] != digest(binary):
        raise RuntimeError('inferior identity changed')
    leaves, edges = Counter(), Counter()
    for path in graph['paths']:
        n = path['count']
        frames = path['leaf_first']
        if n <= 0 or not 0 < len(frames) <= graph['depth_limit']:
            raise ValueError('invalid path')
        for obj, name, offset in frames:
            if obj != 'unmapped' and (obj not in graph['objects'] or offset < 0):
                raise ValueError('invalid object or offset')
        leaves[tuple(frames[0][:2])] += n
        for child, caller in zip(frames, frames[1:]):
            edges[tuple(caller[:2]) + tuple(child[:2])] += n
    total = graph['samples']
    if not (0 < total <= graph['sample_limit'] and sum(leaves.values()) == total
            and sum(graph['unwind'].values()) == total
            and sum(edges.values()) == sum((len(p['leaf_first']) - 1) * p['count']
                                            for p in graph['paths'])):
        raise ValueError('inconsistent sample counts')
    return dict(samples=total, edges=sum(edges.values()), distinct_edges=len(edges))


def debugger(args, cwd, env):
    # Drain diagnostics without spooling backtraces or exposing addresses.
    # Only known status categories cross the diagnostic boundary.
    categories = ('Operation not permitted', 'Permission denied', 'No such file',
                  'Cannot access memory', 'No symbol table', 'Error in sourced command',
                  'Python Exception', 'warning:', 'internal-error', 'No stack')
    counts = Counter()

    def drain(pipe):
        while line := pipe.readline(2048):
            category = next((tag for tag in categories if tag.encode() in line), 'other')
            counts[category] += 1

    with sp.Popen(args, cwd=cwd, env=env, stdin=sp.DEVNULL, stdout=sp.DEVNULL,
                  stderr=sp.PIPE) as process:
        reader = threading.Thread(target=drain, args=(process.stderr,))
        reader.start()
        try:
            code = process.wait(timeout=60)
        finally:
            if process.poll() is None:
                process.kill()
                process.wait()
            reader.join()
            if counts:
                print('GDB diagnostic counts', dict(counts), file=sys.stderr)
        if code:
            raise RuntimeError(f'GDB exited with status {code}')


def sample(command, cwd, env, directory):
    report = directory / 'aggregates.json'
    args = ['gdb', '-nx', '-q', '-batch', '-iex', 'set auto-load off',
            '-iex', 'set debuginfod enabled off', '-iex', 'set index-cache enabled off',
            '-ex', 'source ' + str(AGENT), '--args', *command]
    # This serial driver has no other children. Adopt and reap the inferior
    # even if GDB itself is killed by the outer timeout (PR_SET_CHILD_SUBREAPER).
    if ctypes.CDLL(None).prctl(36, 1, 0, 0, 0):
        raise RuntimeError('cannot supervise debugger descendants')
    try:
        debugger(args, cwd, dict(env, GRAPH_REPORT=str(report)))
    finally:
        children = Path('/proc/thread-self/children')
        while remaining := children.read_text().split():
            for child in map(int, remaining):
                try:
                    os.kill(child, signal.SIGKILL)
                except ProcessLookupError:
                    pass
                os.waitpid(child, 0)
    graph = json.loads(report.read_text())
    graph['conservation'] = validate(graph, command[0])
    return graph


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.output.exists() or digest(BIN) != SHA:
        parser.error('require a new destination and the frozen compiler')
    with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
        directory = Path(tmp)
        binary = directory / 'fixture'
        env = dict(PATH=os.environ['PATH'], HOME=os.environ['HOME'], TMPDIR=tmp, LC_ALL='C',
                   XDG_CACHE_HOME=os.environ['HOME'], DEBUGINFOD_URLS='')
        flags = ['-std=c99', '-O2', '-fomit-frame-pointer', '-fasynchronous-unwind-tables',
                 '-fPIE', '-pie', '-Wall', '-Wextra', '-Werror']
        sp.run(['cc', *flags, FIXTURE, '-o', binary], check=True, timeout=20)
        control, sampled = directory / 'control', directory / 'sampled'
        sp.run([binary, control], cwd=directory, env=env, check=True, timeout=10)
        graph = sample([binary, sampled], directory, env, directory)
        hits = sum(p['count'] for p in graph['paths'] if [f[1] for f in p['leaf_first'][:3]]
                   == ['fixture_leaf', 'fixture_middle', 'main'])
        symbols = sp.check_output(['nm', '-S', '--defined-only', binary], text=True)
        ranges = {name: (int(start, 16), int(size, 16)) for line in symbols.splitlines()
                  if len(line.split()) == 4 for start, size, kind, name in [line.split()]
                  if name in ('fixture_leaf', 'fixture_middle', 'main')}
        for path in graph['paths']:
            for obj, name, offset in path['leaf_first']:
                if name in ranges:
                    start, size = ranges[name]
                    if obj != binary.name or not start <= offset < start + size:
                        raise ValueError('invalid PIE offset')
        if len(ranges) != 3 or hits < 5 or digest(control) != digest(sampled) or digest(BIN) != SHA:
            raise ValueError('fixture chain, output or compiler identity failed')
        result = dict(valid=True, unscored=True, fixture_flags=flags, chain_hits=hits,
                      frozen_compiler_sha256=SHA, control_sha256=digest(control),
                      sampled_sha256=digest(sampled), graph=graph,
                      hashes={p.name: digest(p) for p in [Path(__file__), AGENT, FIXTURE,
                                                         Path(shutil.which('gdb')), Path(shutil.which('cc'))]},
                      max_child_rss_kib=resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss)
        with args.output.open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
        print(graph['conservation'], hits, result['max_child_rss_kib'])


if __name__ == '__main__':
    main()
