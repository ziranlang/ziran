"""Compare offline ZX01 or GUI measurements with the benchmark page's paired rows."""
import argparse
import hashlib
import json
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'website/scripts'))
from site_benchmarks import ASSETS, SOURCE, gui_pairs, paired_cases, require
from site_gui import CATALOG, distill_run


def read(path):
    return json.loads(path.read_bytes())


def change(before, after):
    return dict(before=before, after=after,
                change_pct=100 * (after / before - 1) if before else None)


def runtime_delta(old, new):
    previous, current = paired_cases(old), paired_cases(new)
    require(old['stdin'] == new['stdin'], 'Different stdin bytes')
    require(old['device']['host'] == new['device']['host'], 'Different host')
    require(old['device']['affinity'] == new['device']['affinity'], 'Different CPU affinity')
    require(previous.keys() == current.keys(), 'Different ZX01 workload list')
    rows = []
    for case, cells in current.items():
        require(previous[case].keys() <= cells.keys(), f'Missing reference for {case}')
        for variant in ('startup', 'workload'):
            left, right = (r['matrix'][case]['zx01']['variants'][variant] for r in (old, new))
            require(all(left[k] == right[k] for k in ('rounds', 'reference_stdout')),
                    f'Changed {case} {variant} contract')
        for runtime, metrics in cells.items():
            before = previous[case].get(runtime, {})
            delta = {}
            for key, value in metrics.items():
                if isinstance(value, list):
                    for i, label in enumerate(('median', 'p95')):
                        delta[key + '_' + label] = change(before[key][i] if before else None, value[i])
                else:
                    delta[key] = change(before.get(key), value)
            rows.append(dict(case=case, runtime=runtime, new=not before, metrics=delta))
    return dict(samples=sum(len(cell['samples']) for cells in new['matrix'].values()
                            for cell in cells.values()), rows=rows)


def gui_delta(previous, current, catalog):
    require(current is not None, 'Not a GUI capture')
    before = gui_pairs(previous)
    after = gui_pairs(dict(apps=catalog['apps'], runs=[current]))
    rows, missing = [], {}
    for entry in catalog['apps']:
        app = entry['id']
        raw = current['apps'].get(app, {})
        if app not in after:
            missing[app] = raw.get('failures') or ['No complete native and web pair']
            continue
        native, web = raw['native']['current'], raw['web']
        require(len(native['cold_start_ms']['samples']) == native['sessions'],
                f'Missing native first frame for {app}')
        require(web['visits'] == 10, f'Incomplete web visits for {app}')
        old = before.get(app, {}).get('rows', {})
        for key, values in after[app]['rows'].items():
            left = old.get(key, [None, None])
            rows.append(dict(app=app, metric=key, native=change(left[0], values[0]),
                             web=change(left[1], values[1])))
    return dict(rows=rows, missing=missing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('group', choices=('zx01', 'gui'))
    parser.add_argument('capture', type=Path)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    if args.group == 'zx01':
        baseline = SOURCE
        result = runtime_delta(read(baseline), read(args.capture))
    else:
        baseline = ASSETS / 'gui-benchmarks.json'
        result = gui_delta(read(baseline), distill_run(args.capture), read(Path(CATALOG)))
    result.update(group=args.group, baseline=str(baseline.relative_to(ROOT)),
                  sha256=[hashlib.sha256(p.read_bytes()).hexdigest() for p in (baseline, args.capture)])
    with args.output.open('x') as stream:
        json.dump(result, stream, indent=2, allow_nan=False)
        stream.write('\n')
    print(args.group, len(result['rows']), 'rows, missing', list(result.get('missing', {})))


if __name__ == '__main__':
    main()
