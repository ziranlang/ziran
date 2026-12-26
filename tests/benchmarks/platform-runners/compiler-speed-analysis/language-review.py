"""Recompute fixed language benchmark tables and verify retained evidence."""
import hashlib
import json
from pathlib import Path
import statistics

HERE = Path(__file__).resolve().parent


def main():
    capture = json.loads((HERE / 'languages-final.json').read_text())
    assert capture['valid'] and len(capture['cases']) == 9
    image_count = 0
    for ext, case in capture['cases'].items():
        assert len(case['rows']) == 21
        for version in case['versions'].values():
            assert hashlib.sha256(version['text'].encode()).hexdigest() == version['sha256']
            if ext not in ('jsx', 'tsx', 'html'):
                for command in ('run', 'compile_native', 'native'):
                    assert version[command]['status'] == 0
                expected = '536\n' if version is case['versions']['edit'] else '535\n'
                assert version['verified_stdout'] == expected
                expected_hash = hashlib.sha256(expected.encode()).hexdigest()
                assert version['run']['stdout_sha256'] == version['native']['stdout_sha256'] == expected_hash
        assert case['versions']['original']['image_sha256'] != case['versions']['edit']['image_sha256']
        cells = []
        for mode in ('clean', 'warm', 'edit'):
            rows = [r for r in case['rows'] if r['mode'] == mode]
            assert len(rows) == 7 and {r['trial'] for r in rows} == set(range(7))
            version = case['versions']['edit' if mode == 'edit' else 'original']
            for row in rows:
                assert row['sha256'] == version['image_sha256']
                assert row['source_sha256'] == version['sha256']
            summary = case['summary'][mode]
            assert summary['median_ms'] == statistics.median(r['wall_ms'] for r in rows)
            assert summary['p95_ms'] == max(r['wall_ms'] for r in rows)
            assert summary['cpu_ms'] == statistics.median(r['user_ms'] + r['system_ms'] for r in rows)
            assert summary['rss_kib'] == statistics.median(r['max_rss_kib'] for r in rows)
            cells.append(f"{summary['median_ms']:.2f}/{summary['p95_ms']:.2f}")
        profile = case['profile']['report']
        assert not profile['incomplete'] and not profile['abandoned_scopes']
        assert sum(r['self_ns'] for r in profile['records']) + profile['unscoped_ns'] == profile['elapsed_ns']
        assert case['profile']['sha256'] == case['versions']['original']['image_sha256']
        image_count += len(case['rows']) + 1
        clean = case['summary']['clean']
        assert abs(case['target_10x_ms'] - clean['median_ms'] / 10) < 1e-12
        print(case['language'], *cells, 'clean CPU/RSS', round(clean['cpu_ms'], 2),
              round(clean['rss_kib'] / 1024, 2), '2x cap', round(clean['median_ms'] / 2, 3))
    assert image_count == 198
    print('198 retained images: source/image identities, tables, console receipts and scope accounting verified')


if __name__ == '__main__':
    main()
