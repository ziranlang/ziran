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


def symbolize(addresses, image=COMPILER):
    result = subprocess.run(['addr2line', '-f', '-C', '-e', image],
                            input=''.join(f'{pc:x}\n' for pc in addresses),
                            text=True, capture_output=True, check=True, timeout=60)
    lines = result.stdout.splitlines()
    if len(lines) != len(addresses) * 2:
        raise RuntimeError('incomplete symbol lookup')
    return {pc: {'function': lines[2*i], 'location': lines[2*i+1]}
            for i, pc in enumerate(addresses)}


def dynamic_symbols(image, offsets):
    """Label only addresses inside an exported function's stated size."""
    result = subprocess.run(['nm', '-D', '-S', '--defined-only', image],
                            text=True, capture_output=True, timeout=60)
    functions = []
    if result.returncode == 0:
        for line in result.stdout.splitlines():
            fields = line.split()
            if len(fields) == 4 and fields[2] in ('T', 't', 'W', 'w', 'i', 'I'):
                start, size = int(fields[0], 16), int(fields[1], 16)
                if size:
                    functions.append((start, start + size, fields[3]))
    names = symbolize(offsets, image)
    for pc, info in names.items():
        matches = [(end - start, start, name) for start, end, name in functions
                   if start <= pc < end]
        line = info['location'].rpartition(':')[2].split()[0]
        if len(matches) > 1:
            info.update(addr2line_hint=info['function'], function='??',
                        attribution='ambiguous dynamic symbol ranges',
                        symbol_candidates=[dict(name=name, offset=pc - start)
                                           for _, start, name in sorted(matches)])
        elif line.isdecimal() and int(line) > 0 and not info['location'].startswith('??:'):
            info['attribution'] = 'debug location'
        elif len(matches) == 1:
            _, start, name = min(matches)
            info.update(function=name, symbol_offset=pc - start, attribution='dynamic symbol range')
        else:
            info.update(addr2line_hint=info['function'], function='??', attribution='unresolved')
    return names


def object_samples(path, pcs):
    objects = {}
    for line in path.read_text().splitlines():
        addresses, name = line.split('\t', 1)
        base, start, end = (int(value, 16) for value in addresses.split())
        key = name, base
        objects.setdefault(key, set()).add((start, end))
    grouped, unresolved = {}, Counter()
    for pc in pcs:
        matches = [key for key, ranges in objects.items()
                   if any(start <= pc < end for start, end in ranges)]
        if len(matches) == 1:
            grouped.setdefault(matches[0], Counter())[pc - matches[0][1]] += 1
        else:
            unresolved[pc] += 1
    result = []
    for (name, base), counts in grouped.items():
        image = COMPILER if name == '$COMPILER' else Path(name)
        names = (symbolize(sorted(counts), image) if name == '$COMPILER'
                 else dynamic_symbols(image, sorted(counts))) if image.is_file() else {}
        functions = Counter()
        for pc, count in counts.items():
            functions[names.get(pc, {}).get('function', '??')] += count
        result.append(dict(path=name, base=base, executable_ranges=sorted(objects[name, base]),
                           sha256=digest(image) if image.is_file() else None,
                           sample_count=sum(counts.values()), functions=dict(functions.most_common()),
                           addresses={hex(pc): dict(count=counts[pc], **names.get(pc, {}))
                                      for pc in sorted(counts)}))
    assert sum(o['sample_count'] for o in result) + sum(unresolved.values()) == len(pcs)
    return dict(objects=result, unmapped_or_ambiguous={hex(pc): n for pc, n in unresolved.items()})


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
                  identity_scope='compiler and entry checked before/after; loaded object files hashed after sampling; transitive source inputs not frozen',
                  driver_sha256=digest(Path(__file__)),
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
                    inventory = object_samples(path.with_suffix('.images'), pcs)
                    main = [o for o in inventory['objects'] if o['path'] == '$COMPILER']
                    assert len(main) <= 1
                    main = main[0] if main else dict(sample_count=0, addresses={}, functions={})
                    processes.append(dict(pid=int(path.stem.split('-')[-1]),
                                          image_base=base, image_extent=extent,
                                          raw_pcs=pcs, sample_count=len(pcs),
                                          external_count=len(pcs)-main['sample_count'],
                                          addresses=main['addresses'], functions=main['functions'],
                                          **inventory))
                    path.unlink()
                    path.with_suffix('.images').unlink()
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
