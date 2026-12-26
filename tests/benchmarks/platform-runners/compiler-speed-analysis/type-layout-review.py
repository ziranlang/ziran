"""Check saved type-layout comparisons and report uninstrumented medians."""
import json
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent


def read(label):
    return json.loads((HERE / f'type-layout-{label}.json').read_text())


def review(name, *, load=read, sizes=(248, 208)):
    data = load(name)
    assert data['valid'] and data['app'] == name.removesuffix('-repeat')
    old, new = data['builds']
    assert old['inputs'] == new['inputs'] and old['config'] == new['config']
    assert old['header'] != new['header'] and old['binary'] != new['binary']
    assert (old['size'], new['size']) == sizes
    rows = data['rows']
    assert len(rows) == 18 and all(row['exit'] == 0 for row in rows)
    assert len({(row['image'], row['bytes']) for row in rows}) == 1
    for index, row in enumerate(rows):
        assert row['pair'] == index // 2 and row['metered'] == (index >= 16)
        assert row['mode'] == ('original', 'candidate')[(index // 2 + index) % 2]
    print(name, rows[0]['image'], rows[0]['bytes'])
    for key, scale in [('wall_ns', 1e6), ('diagnostic_cpu_s', .001), ('diagnostic_rss_kib', 1024)]:
        a, b = [[r[key] / scale for r in rows[:16] if r['mode'] == mode]
                for mode in ('original', 'candidate')]
        print(key, 'medians %.3f -> %.3f (%+.2f%%), wins %d/8, maxima %.3f -> %.3f' %
              (median(a), median(b), (median(b) / median(a) - 1) * 100,
               sum(y < x for x, y in zip(a, b)), max(a), max(b)))
    for row in rows[16:]:
        arena = row['arena']
        print(row['mode'], 'retained MiB %.3f' % (arena['largest_used'] / 2**20), arena['attributed'])
    return data['builds']


if __name__ == '__main__':
    fixtures = read('fixtures')['cases']
    assert fixtures['original'] == fixtures['candidate']
    assert len(fixtures['original']) == 46
    assert [k for k, v in fixtures['original'].items() if not v['passed']] == ['typescript-frontend']
    assert 'TS2366' in fixtures['original']['typescript-frontend']['diagnostic']
    practice = review('practice')
    breeze = review('breeze')
    repeat = review('practice-repeat')
    assert practice == breeze == repeat
    current = read('current')['cases']['current']
    assert set(current) == set(fixtures['candidate'])
    assert all(case['passed'] for case in current.values())
    assert not read('breeze-drift')['valid'] and not read('breeze-symlink')['valid']
