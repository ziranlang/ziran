"""Check a selected native compiler against the SDK compiler and package fixtures."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

import languages

ROOT = languages.ROOT
sys.path.insert(0, str(ROOT / 'src/compiler/tools'))
import frontend_package


def check(name, work):
    enabled = languages.NEEDS[name] | {name}
    compiler = ROOT / 'build' / ('ziran-compile-' + '-'.join(sorted(enabled)))
    subprocess.run(['make', '-s', '-j1', 'compiler-languages', 'LANGUAGES=' + name],
                   cwd=ROOT, check=True)
    for lang, (file, text, title) in languages.PROGRAMS.items():
        source = work / file
        source.write_text(text)
        output = work / (lang + '.zx')
        result = languages.compile_with([compiler], source, output)
        if lang not in enabled:
            assert result.returncode and f'this compiler has no {title} support' in result.stderr, \
                (lang, result.stderr[-500:])
            assert not output.exists()
            continue
        assert not result.returncode, (lang, result.stderr[-500:])
        reference = work / ('reference-' + lang + '.zx')
        result = languages.compile_with([languages.HOST], source, reference)
        assert not result.returncode, result.stderr[-500:]
        assert output.read_bytes() == reference.read_bytes(), lang
    package = frontend_package.load_package(name)
    checks = frontend_package.verify_package(package, compiler,
                                             ROOT / 'build/ziran-run', ROOT / 'spec/zx-spec/build/zx01-check',
                                             work, dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    fixtures = package if hasattr(package, 'FIXTURES') else frontend_package.load_module(
        name + '_checks', package.ROOT / 'tests/check.py')
    for label, filename, _ in getattr(fixtures, 'FIXTURES', ()):
        reference = work / ('full-' + label + '.zx')
        subprocess.run([languages.HOST, 'encode', package.ROOT / filename, '-o', reference],
                       env=languages.ENV, check=True)
        assert (work / (label + '.zx')).read_bytes() == reference.read_bytes(), label
    print('PASS', compiler.name, compiler.stat().st_size, 'bytes,', len(checks), 'package results')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('language', choices=languages.PROGRAMS)
    with tempfile.TemporaryDirectory(prefix='native-selection-') as directory:
        check(parser.parse_args().language, Path(directory))
