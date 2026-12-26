"""Unscored Linux/x86-64 fresh-compile CPU-PC diagnostics; preserve raw samples."""
import argparse
from collections import Counter
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import platform
import struct
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
COMPILER = ROOT / 'build/ziran-compile'


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def symbolize(addresses):
    result = subprocess.run(['addr2line', '-f', '-C', '-e', COMPILER],
                            input=''.join(f'{pc:x}\n' for pc in addresses),
                            text=True, capture_output=True, check=True, timeout=60)
    lines = result.stdout.splitlines()
    if len(lines) != len(addresses) * 2:
        raise RuntimeError('incomplete symbol lookup')
    return {pc: {'function': lines[2*i], 'location': lines[2*i+1]}
            for i, pc in enumerate(addresses)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('sources', nargs='+', type=Path)
    parser.add_argument('--runs', type=int, default=3)
    args = parser.parse_args()
    if args.output.exists() or args.runs < 1:
        parser.error('use a new destination and positive runs')
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        parser.error('this diagnostic needs Linux x86-64')
    if os.environ.get('LD_PRELOAD'):
        parser.error('diagnostic requires no existing LD_PRELOAD')
    spec = importlib.util.spec_from_file_location('cold', HERE / 'measure-cold.py')
    cold = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(cold)
    identity = digest(COMPILER)
    inputs = {str(source.resolve()): digest(source) for source in args.sources}
    rows = []
    result = dict(compiler_sha256=identity, inputs=inputs, rows=rows, valid=False,
                  sampling='ITIMER_PROF requested 1000us, interrupted PC only; effective frequency is kernel-dependent',
                  method='fresh process/private XDG; OS caches retained; unscored diagnostics',
                  helper_sha256=digest(HERE / 'sample-hotspots.c'))
    with args.output.open('x') as stream:
        json.dump(result, stream, indent=2)
        stream.write('\n')
    with tempfile.TemporaryDirectory(prefix='ziran-sample-') as temporary:
        directory = Path(temporary)
        library = directory / 'sample.so'
        subprocess.run(['cc', '-O2', '-shared', '-fPIC', '-o', library,
                        HERE / 'sample-hotspots.c', '-ldl'], check=True, timeout=60)
        for repetition in range(args.runs):
            for name in inputs:
                prefix = directory / 'pc'
                previous = {k: os.environ.get(k) for k in ('LD_PRELOAD', 'ZIRAN_SAMPLE_PREFIX')}
                try:
                    os.environ['LD_PRELOAD'] = str(library)
                    os.environ['ZIRAN_SAMPLE_PREFIX'] = str(prefix)
                    row = cold.compile_once(Path(name), False, True)
                finally:
                    for key, value in previous.items():
                        if value is None:
                            os.environ.pop(key, None)
                        else:
                            os.environ[key] = value
                after_binary = digest(COMPILER)
                after_source = digest(Path(name))
                # The helper samples only ziran-compile build, excluding the
                # install/inspect commands and any child programs.
                processes = []
                for path in directory.glob('pc-*.bin'):
                    raw = path.read_bytes()
                    if len(raw) < 24 or len(raw) % 8:
                        raise RuntimeError('truncated sample stream')
                    magic, base, extent = struct.unpack_from('=QQQ', raw)
                    if magic != 0x5a4952414e504331:
                        raise RuntimeError('bad sample header')
                    pcs = list(struct.unpack_from(f'={len(raw)//8-3}Q', raw, 24))
                    relative = [pc-base for pc in pcs if base <= pc < base+extent]
                    counts = Counter(relative)
                    names = symbolize(sorted(counts))
                    functions = Counter()
                    for pc, count in counts.items():
                        functions[names[pc]['function']] += count
                    processes.append(dict(pid=int(path.stem.split('-')[-1]),
                                          image_base=base, image_extent=extent,
                                          raw_pcs=pcs, sample_count=len(pcs),
                                          external_count=len(pcs)-len(relative),
                                          addresses={hex(pc): dict(count=counts[pc], **names[pc])
                                                     for pc in sorted(counts)},
                                          functions=dict(functions.most_common())))
                    path.unlink()
                row.update(source=name, repetition=repetition, processes=processes,
                           compiler_sha256_after=after_binary, source_sha256_after=after_source)
                if not processes or sum(p['sample_count'] for p in processes) < 10:
                    raise RuntimeError('not enough actual CPU samples')
                reference = next((r for r in rows if r['source'] == name), row)
                rows.append(row)
                args.output.write_text(json.dumps(result, indent=2) + '\n')
                if after_binary != identity or after_source != inputs[name]:
                    raise RuntimeError('compiler or entry changed; invalid rows retained')
                if reference['sha256'] != row['sha256']:
                    raise RuntimeError('generated image changed; invalid rows retained')
                largest = max(processes, key=lambda p: p['sample_count'])
                print(Path(name).parent.name, repetition, largest['sample_count'],
                      list(largest['functions'].items())[:8], flush=True)
        result['valid'] = True
        args.output.write_text(json.dumps(result, indent=2) + '\n')


if __name__ == '__main__':
    main()
