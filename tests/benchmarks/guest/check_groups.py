"""Real two-image group checks, with C output oracle and emitted IR proofs."""
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys

spec = importlib.util.spec_from_file_location('guest_check', Path(__file__).with_name('check.py'))
check = importlib.util.module_from_spec(spec)
spec.loader.exec_module(check)

def main():
    out = Path(sys.argv[1]).resolve()
    report = {}
    for consumer, name in enumerate(('groups', 'groups-other')):
        image = out / (name + '.zx')
        digest = hashlib.sha256(image.read_bytes()).hexdigest()
        capture = out / (name + '-ir')
        capture.mkdir(exist_ok=False)
        result = subprocess.run([out / 'groups', image, digest, str(consumer), capture],
                                env=dict(os.environ, LD_LIBRARY_PATH=str(out)),
                                capture_output=True, text=True, timeout=120)
        (out / (name + '.stdout')).write_text(result.stdout)
        (out / (name + '.stderr')).write_text(result.stderr)
        if result.returncode:
            print(result.stdout, end='', flush=True)
            print(result.stderr, end='', file=sys.stderr, flush=True)
        result.check_returncode()
        assert result.stdout.strip() == 'two nonzero roots, shared typed leaf, five portable controls, seven replacement calls, late guards, cancellation/retirement passed'
        assert 'compile failed' not in result.stderr and 'cannot start' not in result.stderr
        close = re.findall(r'^ZXGuest close sha=(.*)$', result.stderr, re.M)
        assert len(close) == 1 and close[0].startswith(digest + ' ')
        stats = dict(re.findall(r'(\w+)=(\d+)', close[0]))
        assert check.compiled_entries(result.stderr, stats) == 7
        assert stats['published'] == stats['attempts'] == '2'
        groups = []
        for path in sorted(capture.glob('group-*.ids')):
            ids = [tuple(map(int, line.split())) for line in path.read_text().splitlines()]
            assert ids[0][0] == 0 and ids[0][1] != 0 and 2 <= len(ids) <= 4
            assert [ordinal for ordinal, _ in ids] == list(range(len(ids)))
            typed_members = {int(callee) for root, callee in re.findall(
                r'^ZXGuest retire root=(\d+) typed_id=(\d+) compiled=\d+$', result.stderr, re.M)
                             if int(root) == ids[0][1]}
            assert typed_members == {runtime_id for _, runtime_id in ids}
            ir = path.with_suffix('.ll').read_text()
            assert 'define' in ir and '@fn_zx_0(' in ir
            direct = re.findall(r'call (?:double|%Value) @scalar_zx_(\d+)\(', ir)
            assert direct, ('No typed dependency call in real guest group', path)
            for ordinal in set(map(int, direct)):
                runtime_id = dict(ids)[ordinal]
                # Identity guard and managed entry must use original runtime ID.
                assert re.search(r'@zx_ir_scalar_target\([^\n]*i32 ' + str(runtime_id) + r'\)', ir)
                assert re.search(r'@zx_ir_scalar_enter\([^\n]*i32 ' + str(runtime_id) + r'\)', ir)
            groups.append(dict(ids=ids, direct_ordinals=direct,
                               ir_sha256=hashlib.sha256(ir.encode()).hexdigest()))
        assert len(groups) == 2
        assert len({runtime_id for group in groups for _, runtime_id in group['ids']}) <= 4
        shared = set(i for _, i in groups[0]['ids']) & set(i for _, i in groups[1]['ids'])
        assert shared, 'No shared dependency across mappings'
        report[name] = dict(image_sha256=digest, groups=groups, stats=stats,
                            portable_controls=5, replacement_calls=7)
        print(name, 'real guards, original IDs, owner counts and mapping retirement passed', flush=True)
    (out / 'group-report.json').write_text(json.dumps(report, indent=2))

if __name__ == '__main__':
    main()
