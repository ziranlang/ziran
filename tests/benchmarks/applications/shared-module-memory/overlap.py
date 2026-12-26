"""Checked Linux decoder workloads. No production runner changes."""
import argparse
from collections import Counter, defaultdict
import csv
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
PAGE = os.sysconf('SC_PAGE_SIZE')


def resident_savings(copies):
    """Each item maps logical page number to independent backing identity."""
    owners = defaultdict(set)
    for pages in copies:
        for number, identity in pages.items():
            owners[number].add(identity)
    return sum(len(ids) - 1 for ids in owners.values()) * PAGE


def wire(paths, images):
    blocks = []
    mappings = []
    for path, image in zip(paths, images):
        stat = path.stat()
        data = image['data']
        pages = {i: (stat.st_dev, stat.st_ino, i) for i, bit in enumerate(image['mask'])
                 if bit == '1'}
        mappings.append(pages)
        blocks.append(Counter(data[i*PAGE:(i+1)*PAGE] for i in pages if (i+1)*PAGE <= len(data)))
    same = images[0]['data'] == images[1]['data']
    extra = resident_savings(mappings)
    common = len(mappings[0].keys() & mappings[1].keys()) * PAGE
    return dict(existing=common-extra, identical=same, identical_gain=extra if same else 0,
                aligned_full_pages=sum((blocks[0] & blocks[1]).values()) if extra else 0)


def trace_ids(path):
    lines = Path(path).read_text().splitlines()
    if lines[0] == 'function_id\tinterpreted\tcompiled':
        if not lines[-1].startswith('loaded\t'):
            raise ValueError('incomplete entry profile')
        return {int(row['function_id']) for row in csv.DictReader(lines[:-1], delimiter='\t')}
    if lines[-1] != '# dropped=0 incomplete=0':
        raise ValueError('incomplete module profile')
    return {int(row['operation'].rsplit('#', 1)[1]) for row in csv.DictReader(lines[:-1], delimiter='\t')
            if row['module'] != 'loaded'}


def inspect(paths, selection, binary):
    data = [path.read_bytes() for path in paths]
    with tempfile.TemporaryDirectory() as tmp:
        args = []
        for i, mode in enumerate(selection):
            if mode in ('init', 'all'):
                args.append(mode)
            else:
                ids = Path(tmp)/str(i)
                ids.write_text(' '.join(map(str, sorted(trace_ids(mode)))))
                args.append(ids)
        output = subprocess.check_output([binary, *paths, *args], text=True)
    images = []
    layouts = []
    for row in output.splitlines():
        tag, *fields = row.split(' ')
        if tag == 'I':
            literal, lookup, header, pointer = map(int, fields[:4])
            image = dict(data=data[len(images)], mask=fields[4], modules=[], functions=[],
                         totals=Counter(literals=literal, lookup=lookup, mapped=fields[4].count('1')*PAGE))
            images.append(image)
        elif tag == 'M':
            slots, lookup, name = fields
            if name.startswith('/'):
                name = Path(name).name
            image['modules'].append(name)
            image['totals'].update(slots=int(slots), lookup=int(lookup))
        elif tag == 'F':
            slack, module, called, decoded, present, count, args, types, debug = map(int, fields[:9])
            signature, name, normalized, refs, raw = fields[9:]
            image['functions'].append(dict(module=image['modules'][module], name=name,
                typed=(signature, normalized), raw=raw, refs=int(refs),
                costs=Counter(allocator_slack=slack, linked=1, executed=called, decoded=decoded, resident=present,
                              opcodes=count*8, operands=args, pointers=count*pointer,
                              signatures=types, debug=debug, headers=header)))
        elif tag == 'L':
            layouts.append(list(map(int, fields)))
        else:
            raise ValueError(tag)
    for path, image, offsets in zip(paths, images, layouts, strict=True):
        if path.read_bytes() != image['data'] or len(offsets) != len(image['functions'])+1:
            raise ValueError('image changed or incomplete layout')
        for f, start, end in zip(image['functions'], offsets, offsets[1:]):
            f['record'] = image['data'][start:end]
            image['totals'].update(f['costs'])
    return images


def matches(left, right):
    # Consume exact matches first. Preserve multiplicity even for repeated stubs.
    for route in ('exact', 'potential'):
        def key(f):
            identity = (f['module'], f['typed'])
            return identity + (f['record'], f['raw']) if route == 'exact' else identity
        pool = defaultdict(list)
        for f in right:
            pool[key(f)].append(f)
        remaining = []
        for f in left:
            if pool[key(f)]:
                pool[key(f)].pop()
                yield route, f
            else:
                remaining.append(f)
        left = remaining
        right = [f for group in pool.values() for f in group]


def costs(rows, service=0, retained=0):
    gross = sum(f['costs']['opcodes'] + f['costs']['operands'] for f in rows)
    bindings = 8 * sum(f['refs'] for f in rows)  # two 32-bit local IDs per relocation
    metadata = 8 * len(rows)  # shared offset and length
    pad = (-(gross + metadata)) % PAGE
    return dict(functions=len(rows), gross=gross, bindings=bindings, metadata=metadata,
                padding=pad, service=service, retained_wire=retained,
                net=gross-bindings-metadata-pad-service-retained)


def compare(paths, selection, binary, service=0, retained=0):
    images = inspect(paths, selection, binary)
    summaries = []
    modules = defaultdict(dict)
    for side, image in zip(('left','right'), images):
        summaries.append(dict(sha256=hashlib.sha256(image['data']).hexdigest(),
                              bytes=len(image['data']), **image['totals']))
        for f in image['functions']:
            modules[f['module']].setdefault(side, Counter()).update(f['costs'])
    groups = defaultdict(list)
    resident = [[f for f in image['functions'] if f['costs']['resident']] for image in images]
    for route, f in matches(*resident):
        groups[route].append(f)
        row = modules[f['module']]
        row[route] = row.get(route, 0) + f['costs']['opcodes'] + f['costs']['operands']
        row['contribution'] = row.get('contribution', 0) + f['costs']['opcodes'] + f['costs']['operands'] - 8*(1+f['refs'])
    ranked = sorted(modules.items(), key=lambda item: -item[1].get('contribution', 0))
    return dict(page_size=PAGE, images=summaries, wire=wire(paths, images),
                exact=costs(groups['exact'],service,retained),
                including_potential=costs(groups['exact']+groups['potential'],service,retained),
                modules=dict(ranked))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('images', nargs=2, type=Path)
    parser.add_argument('--profiles', nargs=2, default=['init','init'])
    parser.add_argument('--service', type=int, default=0)
    parser.add_argument('--retained', type=int, default=0)
    args = parser.parse_args()
    result = compare(args.images, args.profiles, ROOT/'build/overlap', args.service, args.retained)
    print(json.dumps(result, indent=2))
