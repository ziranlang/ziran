"""Count source-level references from shared compiler code to language packages."""
from collections import Counter
import json
from pathlib import Path
import re
import sys

COMPILER = Path(__file__).resolve().parents[4] / 'src/compiler'
sys.path.insert(0, str(COMPILER / 'tools'))
import frontend_package

BASELINE = Path(__file__).with_name('frontend-links.json')
TOKEN = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|'''
                   r'''\#\s*include\s*[<"][^>"\n]+[>"]|\b[A-Za-z_]\w*''', re.S)
ENDING = re.compile(r'"\.(?:c|h|ts|tsx|js|jsx|mjs|cjs|java|kt|kts|go|ps|script|lua|py)"', re.I)
FIELD = re.compile(r'(?:c99|go|java|javascript|kotlin|lua|pascal(?:script)?|python|typescript)(?:_\w+)?')


def symbols():
    # Keep retired entry points visible even after they leave package exports.
    exports = {'python_module', 'python_read_script', 'python_script_inputs', 'python_write_script'}
    for path in (COMPILER / 'frontends').glob('*/package.py'):
        package = frontend_package.load_package(path.parent.name)
        exports.update(package.EXPORTS)
        # Record dispatch can make the parser itself private to a package.
        exports.add(package.NAME + '_parse')
    return exports


def references(path, text, exports):
    counts = Counter()
    # C joins physical lines before recognizing comments or identifiers.
    text = re.sub(r'\\\r?\n', '', text)
    for match in TOKEN.finditer(text):
        token = match[0]
        if token.startswith('#') and 'frontends/' in token:
            counts['include ' + token.split('frontends/')[-1][:-1]] += 1
        elif token in exports:
            counts['symbol ' + token] += 1
        elif ENDING.fullmatch(token):
            counts['ending ' + token[1:-1]] += 1
        elif path == 'core/source.h' and FIELD.fullmatch(token):
            counts['field ' + token] += 1
    return counts


def inventory():
    exports = symbols()
    result = {}
    for folder in ('core', 'semantics', 'codegen', 'driver'):
        for file in (COMPILER / folder).rglob('*'):
            if file.suffix in ('.c', '.h', '.inc', '.def'):
                path = str(file.relative_to(COMPILER))
                counts = references(path, file.read_text(), exports)
                if counts:
                    result[path] = counts
    return result


def check(current):
    baseline = json.loads(BASELINE.read_text())
    growth = []
    for path, counts in current.items():
        for key, count in (counts - Counter(baseline.get(path, {}))).items():
            growth.append(f'{path}: +{count} {key}')
    if growth:
        raise SystemExit('new frontend references in shared code\n' + '\n'.join(sorted(growth)))
    return sum(sum(row.values()) for row in current.values())


if __name__ == '__main__':
    current = inventory()
    if sys.argv[1:] == ['--print']:
        print(json.dumps(current, indent=2, sort_keys=True))
    elif sys.argv[1:]:
        raise SystemExit('usage: frontend_links.py [--print]')
    else:
        print(check(current), 'shared references')
