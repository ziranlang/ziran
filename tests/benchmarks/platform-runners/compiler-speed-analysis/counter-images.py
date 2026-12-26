"""Check the original language fixtures with both counter implementations."""
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile

here = Path(__file__).resolve().parent
bench = runpy.run_path(str(here / 'live-input-measure.py'))
measure, binary, digest = (bench[k] for k in ('measure', 'BIN', 'digest'))
fixtures = json.loads((here / 'languages-final.json').read_text())['cases']
output = Path(sys.argv[1])
production = len(sys.argv) == 3
assert not output.exists()
assert (b'ZIRAN_INPUT_CONTROL' in binary.read_bytes()) != production
expected = {}
if production:
    previous = json.loads(Path(sys.argv[2]).read_text())
    assert previous['valid']
    expected = {row['ext']: row['sha256'] for row in previous['rows']}
result = dict(valid=False, compiler=digest(binary), rows=[])
try:
    with tempfile.TemporaryDirectory(dir=os.getenv('TMPDIR')) as tmp:
        for ext, case in fixtures.items():
            original = case['versions']['original']
            path = Path(tmp) / ('main.' + ext)
            path.write_text(original['text'])
            assert digest(path) == original['sha256']
            for mode in (['production'] if production else ['scalar', 'parallel']):
                with tempfile.TemporaryDirectory(dir=tmp) as trial:
                    row, _ = measure(path, mode, False, Path(trial))
                row.update(ext=ext, mode=mode, source=digest(path))
                result['rows'].append(row)
                assert digest(binary) == result['compiler']
                assert expected.setdefault(ext, row['sha256']) == row['sha256'], ext
            print(ext, expected[ext], flush=True)
            path.unlink()
    result['valid'] = True
except Exception as exc:
    result['error'] = repr(exc)
    raise
finally:
    with output.open('x') as stream:
        json.dump(result, stream, indent=2)
        stream.write('\n')
