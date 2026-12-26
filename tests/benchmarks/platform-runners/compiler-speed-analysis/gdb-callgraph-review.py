"""Independently recount retained caller evidence without running the compiler."""
from collections import Counter
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def read(name):
    return json.loads((HERE / name).read_text())


def table(rows):
    result = {tuple(row[:-1]): row[-1] for row in rows}
    assert len(result) == len(rows), 'duplicate aggregate row'
    return result


def main():
    resolved = read('gdb-callgraph-resolved.json')
    reference = read('library-debug-attribution.json')
    assert resolved['valid'] and resolved['unscored'] and reference['valid']
    assert resolved['reference_sha256'] == digest(HERE / 'library-debug-attribution.json')
    assert resolved['driver_sha256'] == digest(HERE / 'gdb-callgraph-resolve.py')
    for key in ('build_id', 'debug_sha256'):
        assert resolved[key] == reference[key]
    names = {int(pc, 16): symbol for pc, symbol in resolved['libc'].items()}
    assert len(names) == 60 and all(symbol != chr(63) * 2 for symbol in names.values())
    offsets, total_samples, total_edges = set(), 0, 0
    for case, expected in [('breeze', (145, 1533, 116, 29)),
                           ('practice', (64, 746, 42, 22))]:
        name = 'gdb-callgraph-' + case + '.json'
        assert resolved['inputs'][name] == digest(HERE / name)
        data = read(name)
        assert data['valid'] and data['unscored'] and data['case'] == case
        for key in ('image_sha256', 'size'):
            assert data['control'][key] == data['sampled'][key]
        for tool, identity in data['tools'].items():
            assert digest(HERE / tool) == identity, tool
        graph = data['sampled']['graph']
        assert graph['executable_sha256'] == data['compiler_sha256']
        assert graph['objects']['ziran-compile'] == data['compiler_sha256']
        assert graph['objects']['libc.so.6'] == reference['library_sha256']
        leaves, inclusive, edges, callers, hinted_edges = (Counter() for _ in range(5))
        samples = 0
        for path in graph['paths']:
            count = path['count']
            assert isinstance(count, int) and count > 0
            frames = path['leaf_first']
            assert 0 < len(frames) <= graph['depth_limit']
            assert any(obj == 'ziran-compile' and hint == 'main' for obj, hint, pc in frames)
            for child, caller in zip(frames, frames[1:]):
                hinted_edges[tuple(caller[:2]) + tuple(child[:2])] += count
            labels = []
            for obj, hint, pc in frames:
                assert obj in graph['objects'] and isinstance(pc, int) and pc >= 0
                if obj == 'libc.so.6':
                    offsets.add(pc)
                    hint = names[pc]
                labels.append((obj, hint))
            samples += count
            leaves[labels[0]] += count
            for label in set(labels):
                inclusive[label] += count
            for i in range(len(labels) - 1):
                edges[labels[i + 1] + labels[i]] += count
            if labels[0][0] == 'libc.so.6':
                caller = next((symbol for obj, symbol in labels if obj == 'ziran-compile'), chr(63) * 2)
                callers[caller, labels[0][1]] += count
        report = resolved['cases'][case]
        assert samples == graph['samples'] == report['samples']
        assert graph['unwind'] == report['unwind'] == {'complete': samples}
        assert samples <= graph['sample_limit']
        assert graph['conservation'] == dict(samples=samples, edges=sum(edges.values()),
                                             distinct_edges=len(hinted_edges))
        assert sum(hinted_edges.values()) == sum(edges.values())
        for key, actual in [('leaves', leaves), ('inclusive', inclusive),
                            ('caller_to_callee', edges), ('nearest_compiler_to_libc_leaf', callers)]:
            assert table(report[key]) == dict(actual), (case, key)
        objects = Counter()
        for (obj, symbol), count in leaves.items():
            objects[obj] += count
        assert (samples, sum(edges.values()), objects['ziran-compile'], objects['libc.so.6']) == expected
        total_samples += samples
        total_edges += sum(edges.values())
        print(case, dict(samples=samples, edges=sum(edges.values()), leaves=dict(objects),
                         inspected_image_sha256=data['sampled']['image_sha256']))
    assert set(names) == offsets
    prior = {int(pc, 16): row['function'] for pc, row in reference['addresses'].items()}
    shared = offsets & prior.keys()
    assert len(shared) == 21 and all(names[pc] == prior[pc] for pc in shared)
    print(dict(samples=total_samples, edges=total_edges, libc_offsets=len(offsets),
               prior_labels_matched=len(shared), independently_redownloaded_debug_data=False))


if __name__ == '__main__':
    main()
