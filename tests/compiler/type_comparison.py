"""Compares the checker with tsc, and what programs compute with Node."""
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tests/zx-image'))

from loop_shapes import compare  # noqa: E402


def as_tsc(name, cases):
    """CASES are pairs of a short text and the module to check. The checker must refuse
    those that tsc refuses, and no others."""
    with tempfile.TemporaryDirectory() as folder:
        files = []
        for i, (_, text) in enumerate(cases):
            files.append(Path(folder, f'case{i}.ts'))
            files[-1].write_text(text)
        output = subprocess.run(
            [ROOT / 'node_modules/.bin/tsc', '--noEmit', '--strict', '--target', 'esnext', '--lib',
             'esnext', '--pretty', 'false', '--ignoreConfig', *files],
            capture_output=True, text=True, cwd=folder).stdout
        refused = {int(i) for i in re.findall(r'case(\d+)\.ts\(\d+,\d+\): error', output)}
        assert 0 < len(refused) < len(cases) / 2, output[:2000]

        def ours(file):
            return subprocess.run([ROOT / 'build/ziran-compile', 'check', file],
                                  capture_output=True, text=True)

        with ThreadPoolExecutor(4) as pool:
            results = list(pool.map(ours, files))
    wrong = []
    for i, ((text, _), result) in enumerate(zip(cases, results)):
        assert result.returncode in (0, 1), (text, result.returncode, result.stderr)
        if (result.returncode != 0) != (i in refused):
            wrong.append(f'{text}\n  tsc {"refuses" if i in refused else "accepts"} it, '
                         f'ours: {result.stderr.strip()[-160:] or "accepted"}')
    assert not wrong, '\n'.join(wrong)
    print(f'PASS {name}: {len(cases)} cases as in tsc, {len(refused)} of them refused')


def as_node(name, text):
    """The program TEXT must print what it does in Node, interpreted and native."""
    source = ROOT / f'build/{name.replace(" ", "-")}.ts'
    image, binary = source.with_suffix('.zx'), source.with_suffix('.bin')
    source.write_text(text)

    def output(*command):
        return subprocess.run(command, cwd=ROOT, check=True, stdout=subprocess.PIPE, text=True,
                              timeout=120).stdout

    expected = output('node', '--no-warnings', source)
    output('build/ziran-compile', 'build', source, '-o', image)
    compare(f'{name} interpreted', expected, output('build/ziran-run', image))
    output('build/ziran-compile', 'build', source, '--target', 'native', '-o', binary)
    compare(f'{name} native', expected, output(binary))
    for file in source, image, binary:
        file.unlink()
    print(f'PASS {name}: {len(expected.splitlines())} programs as in Node')
