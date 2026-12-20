"""Round-trip the seven pinned ZX01 inputs through the C packed codec and time decoding.

Benchmark only. Packed streams stay in memory. Nothing writes a .zx file, changes the
image format or runs a guest. See README.md.

  packed.py [--compiler PATH]    check, size and time on this checkout (development)
  packed.py --prepare DIR        check on this checkout, then copy the sources and the
                                 verified input records to DIR for another host
  packed.py --measure DIR        on that host: rebuild, self-test, verify and time
"""

import argparse
import gzip
import hashlib
import json
import os
import platform
import shutil
import statistics
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
SOURCES = ('packed.h', 'packed.c', 'bench.c', 'packed.py', 'README.md')
FLAGS = ['-std=c99', '-pedantic-errors', '-Wall', '-Wextra', '-Werror', '-O2']
WORD = struct.Struct('<I')
VARIANTS = ('walk', 'load', 'packed')
ADD_SIZES = ('add_4_bytes', 'add_6_bytes', 'add_10_bytes')


def gzip9(data):
    return len(gzip.compress(data, compresslevel=9, mtime=0))


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def run(command, data=b''):
    result = subprocess.run(command, input=data, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if result.returncode:
        sys.stderr.write(result.stderr.decode(errors='replace'))
        raise SystemExit(f'{command[0]} {command[1]} failed with exit code {result.returncode}')
    return result.stdout


def build(directory, cc):
    """Compile the driver into a private directory, never the SDK build/ folder."""
    directory.mkdir(parents=True, exist_ok=True)
    binary = directory / 'bench'
    run([cc, *FLAGS, '-o', str(binary), str(HERE / 'bench.c'), str(HERE / 'packed.c')])
    version = subprocess.run([cc, '--version'], stdout=subprocess.PIPE, text=True).stdout
    return binary, version.splitlines()[0]


def record(data, table):
    pairs = b''.join(WORD.pack(offset) + WORD.pack(size) for offset, size in table)
    return WORD.pack(len(data)) + data + WORD.pack(len(table)) + pairs


def split_records(blob):
    pos = 0
    while pos < len(blob):
        size, = WORD.unpack_from(blob, pos)
        data = blob[pos + 4:pos + 4 + size]
        count, = WORD.unpack_from(blob, pos + 4 + size)
        end = pos + 8 + size + 8 * count
        table = [WORD.unpack_from(blob, pos + 8 + size + 8 * i) + WORD.unpack_from(blob, pos + 12 + size + 8 * i)
                 for i in range(count)]
        yield blob[pos:end], data, table
        pos = end


def cpu_model():
    try:
        for line in Path('/proc/cpuinfo').read_text().splitlines():
            if line.startswith('model name'):
                return line.split(':', 1)[1].strip()
    except OSError:
        pass
    return platform.processor() or platform.machine()


def cpu_settings():
    """Frequency policy of CPU 0 and the load average, where the host exposes them."""
    settings = {}
    for key, path in (('governor', 'cpu0/cpufreq/scaling_governor'),
                      ('scaling_driver', 'cpu0/cpufreq/scaling_driver'),
                      ('intel_no_turbo', 'intel_pstate/no_turbo'),
                      ('boost', 'cpufreq/boost')):
        try:
            settings[key] = (Path('/sys/devices/system/cpu') / path).read_text().strip()
        except OSError:
            pass
    try:
        settings['loadavg'] = [round(value, 2) for value in os.getloadavg()]
    except OSError:
        pass
    return settings


# ----------------------------------------------------------------- SDK inputs


def sdk():
    root = HERE.parents[3]
    sys.path.insert(0, str(HERE.parent))
    return root


def inspect(compiler, root, name, digest):
    """Validate one pinned image like ../storage.py and return its function table."""
    path = root / name
    info = json.loads(subprocess.check_output([compiler, 'inspect', path, '--details']))
    data = path.read_bytes()
    if info['format'] != 'ZX01' or info['sha256'] != digest or sha256(data) != digest:
        raise SystemExit(f'Input changed since the instruction census: {name}')
    return data, [(item['offset'], item['size']) for item in info['functionTable']]


def storage_stream(data, table):
    """The short_header stream exactly as ../storage.py assembles it."""
    import storage
    stream = bytearray()
    last = 0
    for offset, size in table:
        body = storage.function(data, offset, size)[storage.MODELS.index('short_header')]
        stream += data[last:offset]
        stream += WORD.pack(len(body))
        stream += body
        last = offset + size
    stream += data[last:]
    WORD.pack_into(stream, 8, len(stream))
    return bytes(stream)


def local_inputs(compiler):
    root = sdk()
    census = json.loads((root / 'tests/benchmarks/suites/zx01-instruction-size.json').read_bytes())
    inputs = []
    for group, entry in census.items():
        for name, digest in entry['inputs'].items():
            data, table = inspect(compiler, root, name, digest)
            inputs.append(dict(group=group, name=name, sha256=digest, data=data, table=table))
    return root, census, inputs


# ---------------------------------------------------------------- measurement


def pack_all(bench, inputs):
    for item in inputs:
        stream = run([str(bench), 'pack'], record(item['data'], item['table']))
        item['stream'] = stream
        item['sizes'] = dict(original=[len(item['data']), gzip9(item['data'])],
                             packed=[len(stream), gzip9(stream)])


def quartiles(values):
    if len(values) < 2:
        return dict(median=values[0], p25=values[0], p75=values[0])
    p25, median, p75 = statistics.quantiles(values, n=4, method='inclusive')
    return dict(median=median, p25=p25, p75=p75)


def summarize(inputs, timing):
    """Sizes and ns per instruction per image, per group and for all seven."""
    images = {}
    for item, counts in zip(inputs, timing['images']):
        expected = (counts['bytes'] - counts['ordinary_instruction_bytes'] + counts['packed_padded_bytes'] +
                    4 * counts['functions'])
        if expected != item['sizes']['packed'][0]:
            raise SystemExit(f'{item["name"]}: packed stream length disagrees with the block totals')
        row = dict(group=item['group'], **item['sizes'], stream_sha256=sha256(item['stream']),
                   **{key: counts[key] for key in ('functions', 'blocks', 'instructions', 'operands',
                                                   'escapes', 'extended', 'ordinary_instruction_bytes',
                                                   'packed_instruction_bytes', 'packed_padded_bytes')},
                   add_i32=sum(counts['add_i32']), **dict(zip(ADD_SIZES, counts['add_i32'])),
                   add_other_bytes=counts['add_i32'][3])
        if timing['runs']:
            per = counts['inner'] * counts['instructions']
            row['ns_per_instruction'] = {v: quartiles([ns / per for ns in counts['ns'][v]]) for v in VARIANTS}
        images[item['name']] = row

    groups = {}
    for group in ('examples', 'applications', 'all'):
        members = [(item, counts) for item, counts in zip(inputs, timing['images'])
                   if group == 'all' or item['group'] == group]
        if not members:
            continue
        rows = [images[item['name']] for item, _ in members]
        total = {key: sum(row[key] for row in rows) for key in rows[0] if isinstance(rows[0][key], int)}
        for key in ('original', 'packed'):
            total[key] = [sum(row[key][i] for row in rows) for i in (0, 1)]
        if timing['runs']:
            # Sum the per-pass time of every member within one round, then take the median.
            total['ns_per_instruction'] = {
                v: quartiles([sum(counts['ns'][v][r] / counts['inner'] for _, counts in members) /
                              total['instructions'] for r in range(timing['runs'])])
                for v in VARIANTS}
        groups[group] = total
    return images, groups


def cross_check(root, census, inputs, images, groups):
    """Compare with ../storage.py bytes, its saved snapshot and the census arithmetic."""
    snapshot = json.loads((root / 'tests/benchmarks/suites/zx01-storage.json').read_bytes())
    same_zlib = snapshot['zlib'] == zlib.ZLIB_RUNTIME_VERSION
    notes = []
    for item in inputs:
        if storage_stream(item['data'], item['table']) != item['stream']:
            raise SystemExit(f'{item["name"]}: packed stream differs from storage.py short_header')
        saved = snapshot[item['group']]['images'][item['name']]
        row = images[item['name']]
        if row['original'][0] != saved['bytes'][0] or row['packed'][0] != saved['short_header'][0]:
            raise SystemExit(f'{item["name"]}: stored bytes differ from the storage snapshot')
        if same_zlib and (row['original'][1] != saved['bytes'][1] or row['packed'][1] != saved['short_header'][1]):
            raise SystemExit(f'{item["name"]}: gzip bytes differ from the storage snapshot')
    if not same_zlib:
        notes.append(f'gzip compared with live storage.py bytes only; snapshot zlib {snapshot["zlib"]}')
    for group, entry in census.items():
        totals, mine = entry['totals'], groups[group]
        if mine['packed'][0] != totals['short_header'] or mine['instructions'] != totals['instructions']:
            raise SystemExit(f'{group}: packed total differs from the census short_header total')
        if mine['escapes']:
            raise SystemExit(f'{group}: escapes are outside the census model')
        for key in ('add_i32', *ADD_SIZES):
            if key in totals and mine[key] != totals[key]:
                raise SystemExit(f'{group}: {key} differs from the census')
        if mine['add_other_bytes']:
            raise SystemExit(f'{group}: add.i32 with an unexpected packed size')
    return dict(storage_stream_identical=True, storage_snapshot=True, census=True,
                gzip_snapshot=same_zlib, notes=notes)


def measure(bench, inputs, runs, target):
    pack_all(bench, inputs)
    payload = b''.join(record(item['data'], item['table']) for item in inputs)
    timing = json.loads(run([str(bench), 'time', str(runs), str(target)], payload))
    return timing


def report_header(label, compiler_version, runs, target, selftest, before):
    return dict(label=label, cpu=cpu_model(), machine=platform.machine(), cpu_before=before,
                cpu_after=cpu_settings(), cc=compiler_version, flags=FLAGS,
                zlib=zlib.ZLIB_RUNTIME_VERSION, python=platform.python_version(),
                sources={name: sha256((HERE / name).read_bytes()) for name in SOURCES[:4]},
                clock='CLOCK_MONOTONIC', runs=runs, instructions_per_sample=target,
                selftest=selftest.decode().splitlines())


def show(report):
    print(f'{report["label"]}: {report["cpu"]}, {report["cc"]}, {report["runs"]} runs, '
          f'governor {report["cpu_before"].get("governor", "unknown")}, '
          f'load {report["cpu_before"].get("loadavg", "unknown")}')
    print(f'{"Input":40} {"instr":>8} {"orig B":>10} {"packed B":>10} {"orig gz":>10} {"packed gz":>10}'
          + ('' if not report['runs'] else f' {"walk":>7} {"load":>7} {"packed":>7}'))
    rows = list(report['images'].items()) + [(f'[{k}]', v) for k, v in report['groups'].items()]
    for name, row in rows:
        line = (f'{name[-40:]:40} {row["instructions"]:>8,} {row["original"][0]:>10,} {row["packed"][0]:>10,} '
                f'{row["original"][1]:>10,} {row["packed"][1]:>10,}')
        if report['runs']:
            line += ''.join(f' {row["ns_per_instruction"][v]["median"]:>7.2f}' for v in VARIANTS)
        print(line)
    if report['runs']:
        print('Decode columns: median ns per instruction. walk validates ordinary words in place; '
              'load also copies them; packed decodes to the same words as load.')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--compiler', type=Path, help='SDK compiler for inspect (default: build/ziran-compile)')
    parser.add_argument('--cc', default='cc')
    parser.add_argument('--build-dir', type=Path, help='private directory for the C driver (default: temporary)')
    parser.add_argument('--runs', type=int, default=31, help='timed rounds; 0 skips timing')
    parser.add_argument('--target', type=int, default=2000000, help='instructions decoded per sample')
    parser.add_argument('--label', help='timing label (default: development)')
    parser.add_argument('--output', type=Path, help='write the JSON report here')
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument('--prepare', type=Path, metavar='DIR')
    mode.add_argument('--measure', type=Path, metavar='DIR')
    options = parser.parse_args()

    before = cpu_settings()
    with tempfile.TemporaryDirectory(prefix='zx01-packed-') as scratch:
        build_dir = options.build_dir or Path(scratch)
        if options.measure:
            build_dir = options.build_dir or options.measure / 'build'
        bench, version = build(build_dir, options.cc)
        selftest = run([str(bench), 'selftest'])

        if options.measure:
            manifest = json.loads((options.measure / 'manifest.json').read_bytes())
            blob = (options.measure / 'inputs.bin').read_bytes()
            inputs = []
            for entry, (_, data, table) in zip(manifest['inputs'], split_records(blob), strict=True):
                if sha256(data) != entry['sha256']:
                    raise SystemExit(f'{entry["name"]}: input digest differs from the manifest')
                inputs.append(dict(entry, data=data, table=table))
            timing = measure(bench, inputs, options.runs, options.target)
            for item, entry in zip(inputs, manifest['inputs']):
                if sha256(item['stream']) != entry['stream_sha256']:
                    raise SystemExit(f'{item["name"]}: packed stream differs from the prepared host')
            checks = dict(prepared_streams_identical=True, prepared=manifest['checks'])
        else:
            compiler = (options.compiler or HERE.parents[3] / 'build/ziran-compile').resolve()
            root, census, inputs = local_inputs(compiler)
            timing = measure(bench, inputs, 0 if options.prepare else options.runs, options.target)
            checks = None

        images, groups = summarize(inputs, timing)
        if checks is None:
            checks = cross_check(root, census, inputs, images, groups)
        report = report_header(options.label or ('development' if not options.measure else 'measure'),
                               version, timing['runs'], options.target, selftest, before)
        report.update(checks=checks, images=images, groups=groups)

        if options.prepare:
            options.prepare.mkdir(parents=True, exist_ok=True)
            for name in SOURCES:
                shutil.copyfile(HERE / name, options.prepare / name)
            (options.prepare / 'inputs.bin').write_bytes(
                b''.join(record(item['data'], item['table']) for item in inputs))
            manifest = dict(inputs=[dict(group=item['group'], name=item['name'], sha256=item['sha256'],
                                         stream_sha256=sha256(item['stream'])) for item in inputs],
                            checks=checks, sizes=dict(images=images, groups=groups))
            (options.prepare / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
        if options.output:
            options.output.write_text(json.dumps(report, indent=2) + '\n')
        if options.measure and not options.output:
            (options.measure / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
        show(report)
        print('checks:', json.dumps(checks))


if __name__ == '__main__':
    main()
