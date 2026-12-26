"""Run C99 saved-image fixture oracles on the existing canonical compiler, no rebuild."""
import argparse
import json
import os
from pathlib import Path
import runpy
import subprocess as sp
import tempfile

HERE = Path(__file__).resolve().parent
P = runpy.run_path(str(HERE/'memory-profile.py'))
ROOT, BIN, digest, command, publish = (P[k] for k in ('ROOT', 'BIN', 'digest', 'command', 'publish'))
PACKAGE = ROOT/'src/compiler/frontends/c99'
RUNNER = ROOT/'build/ziran-run'
CHECK = PACKAGE/'tests/check.py'


def inputs():
    return dict(compiler=digest(BIN), runner=digest(RUNNER),
                fixtures={p.name: digest(p) for p in
                          (CHECK, PACKAGE/'tests/main.c', PACKAGE/'tests/static_values.c',
                           PACKAGE/'tests/adjacent_strings.c', Path(__file__))})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    if args.output.exists():
        parser.error('require a new output destination')
    before = inputs()
    result = dict(valid=False, identity=before, cases={})
    try:
        fixtures = runpy.run_path(str(CHECK))['FIXTURES']
        with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
            work = Path(tmp)
            env = P['environment'](work)
            for name, source, oracle in fixtures:
                expected = oracle(PACKAGE, work)
                image = work/(name+'.zx')
                row = result['cases'][name] = {}
                command([BIN, 'build', PACKAGE/source, '--target', 'zx', '-o', image],
                        ROOT, env, row, timeout=60)
                command([BIN, 'inspect', image], ROOT, env, {}, timeout=30)
                output = sp.check_output([RUNNER, image], cwd=ROOT, env=env, timeout=20)
                if len(output) > 8192 or output.decode() != expected:
                    raise ValueError('C99 saved image differs from fixture oracle')
                row.update(image_sha256=digest(image), image_bytes=image.stat().st_size,
                           output=expected, inspected=True, oracle_matches=True)
            if inputs() != before:
                raise ValueError('compiler, runner or fixture changed')
            result['valid'] = True
    except Exception as exc:
        result['error_category'] = type(exc).__name__
        raise
    finally:
        publish(args.output, result)
    print('Three C99 saved-image fixture oracles passed; includes 4096 fragments and narrow/wide/null cases.')


if __name__ == '__main__':
    main()
