#!/usr/bin/env python3
"""Inventory SDK library entries and generate six frontend operation examples."""
import argparse
import ast
import importlib.util
import json
from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent / 'python-libs'))
_front_spec = importlib.util.spec_from_file_location('python_example_frontends', HERE.parent / 'python-libs/generate.py')
front = importlib.util.module_from_spec(_front_spec)
_front_spec.loader.exec_module(front)

# Extend the shared renderer locally for SDK records, optional values and constructors.
_base_render = front.render

def render(node, lang):
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'cell':
        initial = render(node.args[0], lang)
        if lang == 'c99':
            return 'zx_call(zx_import("../../state.c", "cell"), ' + initial + ')'
        return {'java': 'Library._cell', 'python': 'm._cell'}.get(lang, 'cell') + '(' + initial + ')'
    if lang == 'lua' and isinstance(node, ast.Attribute) and node.attr in ('end', 'function', 'local', 'repeat', 'until', 'then', 'else', 'elseif', 'do', 'if', 'for', 'while', 'return', 'break', 'in', 'and', 'or', 'not', 'nil', 'true', 'false'):
        return render(node.value, lang) + '[' + front.literal(node.attr, lang) + ']'
    userdata = {'files/workspace': ('workspace', 'writer', 'reader'), 'sqlite/sqlite': ('database',), 'gnumeric/workbook': ('book',)}
    if lang == 'lua' and front.CURRENT and isinstance(node, ast.Call) and isinstance(node.func, ast.Attribute) and isinstance(node.func.value, ast.Name) and node.func.value.id in userdata.get(front.CURRENT['module'], ()):
        return render(node.func.value, lang) + ':' + node.func.attr + '(' + ', '.join(render(arg, lang) for arg in node.args) + ')'
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'wait_write':
        return 'wait_write(' + render(node.args[0], lang) + ')'
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'contains':
        collection, item = [render(arg, lang) for arg in node.args]
        if lang == 'lua':
            return 'contains(' + collection + ', ' + item + ')'
        if lang == 'python':
            return '(' + item + ' in ' + collection + ')'
        if lang == 'c99':
            return 'zx_method(' + collection + ', "includes", ' + item + ')'
        return collection + '.includes(' + item + ')'
    if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.USub) and isinstance(node.operand, ast.Constant):
        return front.literal(-node.operand.value, lang)
    if isinstance(node, ast.List) and not node.elts and lang == 'c99':
        return 'zxv_array()'
    if isinstance(node, ast.Dict) and not node.keys and lang == 'c99':
        return 'zx_object()'
    if isinstance(node, ast.Dict) and lang == 'python':
        pairs = [render(part, lang) for key, value in zip(node.keys, node.values) for part in (key, value)]
        return '_record(' + ', '.join(pairs) + ')'
    if isinstance(node, ast.Attribute) and lang == 'ts' and not (isinstance(node.value, ast.Name) and node.value.id == 'm'):
        return '(' + render(node.value, lang) + ' as any).' + node.attr
    if isinstance(node, ast.Subscript) and lang == 'ts':
        return '(' + render(node.value, lang) + ' as any)[' + render(node.slice, lang) + ']'
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'is_undefined':
        value = render(node.args[0], lang)
        if lang == 'c99':
            return 'zx_bool(zx_equal(' + value + ', zxv_undefined()))'
        if lang == 'java':
            return 'Library._isUndefined(' + value + ')'
        if lang == 'python':
            return 'm._isUndefined(' + value + ')'
        if lang == 'lua':
            return '(' + value + ' == nil)'
        return '(typeof ' + value + ' == "undefined")'
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'length':
        value = render(node.args[0], lang)
        if lang == 'python':
            return 'len(' + value + ')'
        if lang == 'lua':
            return '#(' + value + ')'
        if lang == 'c99':
            return 'zx_length(' + value + ')'
        if lang == 'java':
            return 'Values.get(' + value + ', "length")'
        return value + '.length'
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'construct':
        call = ast.Call(func=node.args[0], args=node.args[1:], keywords=[])
        return ('new ' if lang in ('ts', 'js') else '') + render(call, lang)
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'equal':
        args = [render(arg, lang) for arg in node.args]
        if lang in ('java', 'c99'):
            return ('Values.equal(' + ', '.join(args) + ')' if lang == 'java' else 'zx_bool(zx_equal(' + ', '.join(args) + '))')
        return '(' + args[0] + ' == ' + args[1] + ')'
    return _base_render(node, lang)

front.render = render

LANGS = front.LANGS
FILES = dict(zip(LANGS, ('main.py', 'main.ts', 'main.js', 'main.lua', 'main.c', 'Main.java')))


def specs(group=None):
    result = {}
    for path in sorted(HERE.glob('specs_*.py')):
        if group and path.stem != 'specs_' + group:
            continue
        spec = importlib.util.spec_from_file_location(path.stem, path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        for key, value in module.CASES.items():
            if key in result:
                raise ValueError('Duplicate operation ownership: ' + key)
            result[key] = value
    return result


def inventory():
    python = {row['source'] for row in json.loads((HERE.parent / 'python-libs/inventory.json').read_text())}
    result = []
    for manifest in sorted((ROOT / 'modules').glob('*/zx-package.json')):
        package = json.loads(manifest.read_text())
        for name, value in package.get('entries', {}).items():
            if value.get('kind') != 'library':
                continue
            source = manifest.parent.name + '/' + value['source']
            if source in python:
                continue
            result.append(dict(module=manifest.parent.name + '/' + name,
                               source=source, package=package['name'], entry=name))
    return result


def generate(entry, operations):
    front.PREFIX = '../../../../modules/'
    front.CASES = {Path(entry['source']).name: operations}
    path = front.PREFIX + entry['source']
    folder = HERE / 'entries' / re.sub(r'[^a-zA-Z0-9_]', '_', entry['module'])
    folder.mkdir(parents=True, exist_ok=True)
    trees = [ast.parse(source) for source, _ in operations]
    cells = any(isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'cell'
                for tree in trees for node in ast.walk(tree))
    polling = any(isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'wait_write' for tree in trees for node in ast.walk(tree))
    names = sorted({node.attr for tree in trees for node in ast.walk(tree)
                    if isinstance(node, ast.Attribute) and isinstance(node.value, ast.Name) and node.value.id == 'm'})
    bridge = ['#include <zx.h>', 'static Value is_undefined(Value value) { return zx_bool(zxv_equal(value, zxv_undefined())); }', 'static void zx_module_init(void) {', 'Value api = zx_object();', 'zx_set(api, "_isUndefined", zxv_callback(is_undefined));', 'zxv_export("_isUndefined", zx_get(api, "_isUndefined"), "(value: any) => boolean");', 'zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"), "(...pairs: any[]) => any");']
    if polling:
        bridge += [f'zx_set(api, "_sleep", zx_import("{front.PREFIX}process/process.ts", "sleep"));', 'zxv_export("_sleep", zx_get(api, "_sleep"), "(milliseconds: number) => boolean");']
    if cells:
        bridge += ['zx_set(api, "_cell", zx_import("../../state.c", "cell"));',
                   'zxv_export("_cell", zx_get(api, "_cell"), "(initial: any) => any");']
    for name in names:
        bridge += [f'Value v_{name} = zx_import("{path}", "{name}");',
                   f'zx_set(api, "{name}", v_{name});', f'zxv_export("{name}", v_{name}, "any");']
    signature = '{ _isUndefined(value: any): boolean; ' + ('_cell(initial: any): any; ' if cells else '') + ('_sleep(milliseconds: number): boolean; ' if polling else '') + '; '.join(name + ': any' for name in names) + ' }'
    bridge += [f'zxv_export("Library", api, {json.dumps(signature)});', '}']
    (folder / 'binding.c').write_text('\n'.join(bridge) + '\n')
    (folder / 'java.bindings').write_text('examples.Library ./binding.c\nexamples.Values ../../../python-libs/values.c\n')
    notice = f'Generated by examples/module-libraries/generate.py; {entry["package"]}:{entry["entry"]}; modules/{entry["source"]}.'
    for lang in LANGS:
        code = front.body(entry, lang)
        if lang == 'ts':
            code = re.sub(r'^(const \w+) =', r'\1: any =', code, flags=re.M)
        if lang == 'python':
            text = '# ' + notice + '\nimport binding as m\nfrom binding import _record\ndef add(a, b):\n    return a + b\n\n' + code + '\n'
        elif lang in ('ts', 'js'):
            callback = '(a: number, b: number)' if lang == 'ts' else '(a, b)'
            text = '// ' + notice + f'\nimport {{ print }} from "ziran";\nimport * as m from "{path}";\nconst add = ' + callback + ' => a + b;\nexport function main() {\n' + code + '\n}\n'
        elif lang == 'lua':
            text = '-- ' + notice + f'\nlocal m = require("{path}")\nlocal values = require("../../../python-libs/values.c")\nlocal function add(a, b) return a + b end\n' + code + '\n'
        elif lang == 'c99':
            code = code.replace(', add,', ', zxv_callback(add),')
            text = '// ' + notice + '\n#include <zx.h>\n#include <math.h>\nstatic Value add(double a, double b) { return zx(a + b); }\nint main(void) {\n' + code + '\nreturn 0;\n}\n'
        else:
            code = re.sub(r'\bm\.', 'Library.', code).replace('.partial(add,', '.partial(Values.add,')
            text = '// ' + notice + '\nimport examples.Library;\nimport examples.Values;\npublic class Main { public static void main(String[] args) {\n' + code + '\n} }\n'
        if cells and lang in ('ts', 'js'):
            text = text.replace('import * as m', 'import { cell } from "../../state.c";\nimport * as m')
        if cells and lang == 'lua':
            text = text.replace('local m = require', 'local cell = require("../../state.c").cell\nlocal m = require')
        if polling:
            # Completion is observed in each frontend, with at most 500 real 10ms waits.
            # This helper does not execute the operation or synthesize its result.
            helpers = {
                'python': 'def wait_write(write):\n    for attempt in range(500):\n        if write.done() or write.failed() or write.conflict():\n            return True\n        m._sleep(10)\n    return False\n\n',
                'lua': 'local sleep = require("' + front.PREFIX + 'process/process.ts").sleep\nlocal function wait_write(write)\n  for attempt = 1, 500 do\n    if write.done() or write.failed() or write.conflict() then return true end\n    sleep(10)\n  end\n  return false\nend\n',
                'c99': 'static Value wait_write(Value write) {\n  for (int attempt = 0; attempt < 500; attempt++) {\n    if (zx_truth(zx_method(write, "done")) || zx_truth(zx_method(write, "failed")) || zx_truth(zx_method(write, "conflict"))) return zx_bool(1);\n    zx_call(zx_import("' + front.PREFIX + 'process/process.ts", "sleep"), zx(10));\n  }\n  return zx_bool(0);\n}\n',
                'java': 'interface PendingWrite { boolean done(); boolean failed(); boolean conflict(); }\nstatic boolean wait_write(PendingWrite write) {\n  for (int attempt = 0; attempt < 500; attempt++) {\n    if (Values.equal(write.done(), true) || Values.equal(write.failed(), true) || Values.equal(write.conflict(), true)) return true;\n    Library._sleep(10);\n  }\n  return false;\n}\n',
            }
            if lang in ('ts', 'js'):
                annotation = ': any' if lang == 'ts' else ''
                helper = 'import { sleep } from "' + front.PREFIX + 'process/process.ts";\nfunction wait_write(write' + annotation + ') {\n  for (let attempt = 0; attempt < 500; attempt++) {\n    if (write.done() || write.failed() || write.conflict()) return true;\n    sleep(10);\n  }\n  return false;\n}\n'
                text = text.replace('export function main()', helper + 'export function main()')
            elif lang == 'java':
                text = text.replace('public class Main {', 'public class Main {\n' + helpers[lang])
            elif lang == 'c99':
                text = text.replace('int main(void)', helpers[lang] + 'int main(void)')
            elif lang == 'python':
                text = text.replace('def add(a, b):', helpers[lang] + 'def add(a, b):')
            else:
                text = text.replace('local function add', helpers[lang] + 'local function add')
        if lang == 'lua' and any(isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'contains' for tree in trees for node in ast.walk(tree)):
            helper = 'local function contains(items, wanted)\n  for index = 1, #items do\n    if items[index] == wanted then return true end\n  end\n  return false\nend\n'
            text = text.replace('local function add', helper + 'local function add')
        (folder / FILES[lang]).write_text(text)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', action='append')
    parser.add_argument('--spec', help='Limit generation to an operation group, e.g. core')
    args = parser.parse_args()
    operations = specs(args.spec)
    entries = inventory()
    for entry in entries:
        entry['example'] = entry['module'] in operations
        if entry['example'] and (not args.module or entry['module'] in args.module):
            generate(entry, operations[entry['module']])
    if not args.module and not args.spec:
        (HERE / 'inventory.json').write_text(json.dumps(entries, indent=2) + '\n')
    print(f'{len(entries)} SDK entries; {sum(entry["example"] for entry in entries)} have operation examples; six frontends')


if __name__ == '__main__':
    main()
