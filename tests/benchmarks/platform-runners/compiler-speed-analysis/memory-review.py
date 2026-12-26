"""Recount committed memory diagnostics without executing the compiler."""
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent


def load(name):
    result = json.loads((HERE/name).read_text())
    assert result['valid'] and result['unscored']
    return result


def main():
    fixture = load('memory-fixture.json')
    assert fixture['capture']['valid']
    expected = dict(calls=2, chunks=4, used=1184160, capacity=1249664,
                    maximum_used=1184160, maximum_capacity=1249664)
    assert fixture['capture']['fixture']['arena_release_totals'] == {'fixture_phase': expected}
    assert fixture['capture']['output_sha256'] == fixture['capture']['sampled_sha256']
    for name in ('missing_boundary', 'wrong_layout'):
        assert fixture['capture']['negatives'][name]['valid'] is False
    compiler = None
    for case in ('breeze', 'practice'):
        row = load('memory-'+case+'.json')
        identity, capture = row['identity'], row['capture']
        if compiler is None:
            compiler = identity['compiler']
        assert identity['compiler'] == compiler
        assert identity['allocator_inputs'] == fixture['identity']['allocator_inputs']
        for name, value in fixture['identity']['tools'].items():
            assert identity['tools'][name] == value
            assert hashlib.sha256((HERE/name).read_bytes()).hexdigest() == value
        control, diagnostic = capture['control'], capture['diagnostic']
        assert control['image_sha256'] == diagnostic['image_sha256']
        assert control['image_bytes'] == diagnostic['image_bytes'] > 0
        assert diagnostic['valid'] and diagnostic['unscored']
        groups = diagnostic['arena_release_totals']
        assert sum(v['calls'] for v in groups.values()) == diagnostic['free_calls']
        assert sum(v['chunks'] for v in groups.values()) == diagnostic['chunks_walked']
        for group in groups.values():
            assert 0 <= group['maximum_used'] <= group['maximum_capacity'] <= group['capacity']
            assert group['maximum_used'] <= group['used'] <= group['capacity']
        boundaries = diagnostic['boundaries']
        for phase, counts in diagnostic['phase_counts'].items():
            assert counts['entry'] == counts['returned'] > 0
            for suffix, key in [('entry', 'entry'), ('return', 'returned')]:
                assert sum(r['boundary'] == phase+'.'+suffix for r in boundaries) == counts[key]
        for boundary in boundaries:
            assert all(v >= 0 for k, v in boundary.items() if k.endswith('_kib'))
            if 'arena' in boundary:
                arena = boundary['arena']
                assert arena['capacity']-arena['used'] == arena['slack'] >= 0
                assert arena['headers'] == arena['chunks']*64
        name = 'source_free.compile_source.'
        before = next(r for r in boundaries if r['boundary'] == name+'entry')
        after = next(r for r in boundaries if r['boundary'] == name+'return')
        arena = before['arena']
        assert arena['used'] == groups['compile_source']['used']
        assert arena['capacity'] == groups['compile_source']['capacity']
        print(case, 'used/capacity/slack MiB', *(round(arena[k]/2**20, 3)
                                               for k in ('used', 'capacity', 'slack')),
              'RSS before/after MiB', before['status.VmRSS_kib']/1024,
              after['status.VmRSS_kib']/1024,
              'direct command max-child RSS MiB', control['command_metrics']['diagnostic_rss_kib']/1024)
    print('Fixture, negatives, identity, chunk/event conservation, boundaries and images verified.')


if __name__ == '__main__':
    main()
