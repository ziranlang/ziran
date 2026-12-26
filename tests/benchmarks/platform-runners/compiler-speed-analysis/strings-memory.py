"""Capture current real-app allocations after the C99 join change, without shared rebuilds.

Historical comparisons span compiler epochs and are diagnostic, never scored speedups.
"""
import argparse
import json
import os
from pathlib import Path
import runpy
import tempfile

HERE = Path(__file__).resolve().parent
A = runpy.run_path(str(HERE/'allocation-profile.py'))


def identity():
    return dict(allocation=A['identity'](), driver=A['digest'](Path(__file__)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('case', choices=('breeze', 'practice'))
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('require a new destination')
    before = identity()
    result = dict(valid=False, unscored=True, identity=before, fixture={}, capture={})
    try:
        with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
            work = Path(tmp)
            fixture, app = work/'fixture', work/'app'
            fixture.mkdir()
            app.mkdir()
            A['fixture'](fixture, result['fixture'])
            A['app'](args.case, app, result['capture'])
            if identity() != before:
                raise ValueError('compiler, archives, allocator, frontend or tool drift')
            baseline = json.loads((HERE/f'allocation-{args.case}.json').read_text())
            old, new = baseline['capture'], result['capture']
            result['historical_comparison'] = dict(
                baseline=f'allocation-{args.case}.json',
                baseline_sha256=A['digest'](HERE/f'allocation-{args.case}.json'),
                sources_match=old['sources'] == new['sources'],
                references_match=old['references'] == new['references'],
                images_match=old['control']['image_sha256'] == new['control']['image_sha256'],
                baseline_arena_used=old['meter']['largest_used'],
                current_arena_used=new['meter']['largest_used'],
                isolated_compiler_change=False,
                scored_speedup=False)
            result['valid'] = True
    except Exception as exc:
        result['error_category'] = type(exc).__name__
        raise
    finally:
        A['publish'](args.output, result)
    print(args.case, 'current real-app allocations accepted; historical comparison unscored')


if __name__ == '__main__':
    main()
