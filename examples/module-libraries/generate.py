#!/usr/bin/env python3
"""Inventory SDK library entries and generate six frontend operation examples."""
import argparse
import ast
import importlib.util
import json
from pathlib import Path
import re
import sys
import textwrap

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE.parent / 'python-libs'))
import callbacks
_front_spec = importlib.util.spec_from_file_location('python_example_frontends', HERE.parent / 'python-libs/generate.py')
front = importlib.util.module_from_spec(_front_spec)
_front_spec.loader.exec_module(front)

# Extend the shared renderer locally for SDK records, optional values and constructors.
_base_render = front.render
_base_literal = front.literal
CALLBACKS = {}
PROCESS = 'ziran/process/process'


def literal(value, lang):
    if lang == 'java' and isinstance(value, str) and len(_base_literal(value, lang)) > 70:
        # Explicit small pieces preserve exact fixture bytes and keep Java
        # formatting stable across repeated clang-format passes.
        pieces, piece = [], ''
        for character in value:
            if len(_base_literal(piece + character, lang)) > 48:
                pieces.append(_base_literal(piece, lang))
                piece = ''
            piece += character
        pieces.append(_base_literal(piece, lang))
        return '(' + ' +\n'.join(pieces) + ')'
    return _base_literal(value, lang)


front.literal = literal

def fixture_path(module):
    """Import a fixture here by path and a library by its package entry."""
    return module if module.startswith('ziran/') else '../../' + module


def fixture_alias(module, name):
    return '_fixture_' + re.sub(r'[^a-zA-Z0-9_]', '_', module) + '_' + name


def render(node, lang):
    callback = callbacks.expression(node, lang, CALLBACKS, render)
    if callback is not None:
        return callback
    if isinstance(node, ast.Compare) and len(node.ops) == 1 and isinstance(node.ops[0], (ast.Lt, ast.LtE, ast.Gt, ast.GtE)):
        # Numeric assertions stay in each frontend, including Java unboxing.
        left, right = render(node.left, lang), render(node.comparators[0], lang)
        operator = {ast.Lt: '<', ast.LtE: '<=', ast.Gt: '>', ast.GtE: '>='}[type(node.ops[0])]
        if lang == 'c99':
            return f'zx_bool(zx_number({left}) {operator} zx_number({right}))'
        if lang == 'java':
            return f'((double) ({left}) {operator} (double) ({right}))'
        return f'({left} {operator} {right})'
    if isinstance(node, ast.Compare) and len(node.ops) == 1 and isinstance(node.ops[0], (ast.Eq, ast.NotEq)):
        left, right = render(node.left, lang), render(node.comparators[0], lang)
        negate = isinstance(node.ops[0], ast.NotEq)
        if lang == 'c99':
            return 'zx_bool(' + ('!' if negate else '') + 'zx_equal(' + left + ', ' + right + '))'
        if lang == 'java':
            return ('!' if negate else '') + 'Values.equal(' + left + ', ' + right + ')'
        op = ('~=' if negate else '==') if lang == 'lua' else ('!=' if negate else '==') if lang == 'python' else ('!==' if negate else '===')
        return '(' + left + ' ' + op + ' ' + right + ')'
    if isinstance(node, ast.Attribute) and lang == 'java' and isinstance(node.value, ast.Name):
        parameters = {argument.arg for _, _, callback in CALLBACKS.values() for argument in callback.args.args}
        if node.value.id in parameters:
            return 'Values.get(' + render(node.value, lang) + ', ' + json.dumps(node.attr) + ')'
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'fixture':
        module, name = [ast.literal_eval(arg) for arg in node.args[:2]]
        alias = fixture_alias(module, name)
        args = ', '.join(render(arg, lang) for arg in node.args[2:])
        if lang == 'c99':
            return 'zx_call(zx_import("' + fixture_path(module) + '", "' + name + '")' + (', ' + args if args else '') + ')'
        return {'python': 'm.', 'java': 'Library.'}.get(lang, '') + alias + '(' + args + ')'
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
        value = -node.operand.value
        # SDK number parameters use doubles. Preserve values outside Java's int
        # range with an exactly representable double literal at this boundary.
        return front.literal(value, lang) + ('.0' if lang == 'java' and isinstance(value, int) and not -2147483648 <= value <= 2147483647 else '')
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
        # Every frontend invokes the constructor API as an ordinary call: the
        # C export builds and returns the value. Only TypeScript checks the
        # declared type, and a declared class needs `new` there.
        call = ast.Call(func=node.args[0], args=node.args[1:], keywords=[])
        declared = front.CURRENT and (front.CURRENT['module'].startswith('gdx/') or front.CURRENT['module'] in
                                      ('bytes/encoding', 'process/async-hooks', 'react/sound', 'three/three'))
        return ('new ' if lang == 'ts' and declared else '') + render(call, lang)
    if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'equal':
        args = [render(arg, lang) for arg in node.args]
        if lang in ('java', 'c99'):
            return ('Values.equal(' + ', '.join(args) + ')' if lang == 'java' else 'zx_bool(zx_equal(' + ', '.join(args) + '))')
        return '(' + args[0] + ' == ' + args[1] + ')'
    return _base_render(node, lang)

front.render = render

LANGS = front.LANGS
FILES = dict(zip(LANGS, ('main.py', 'main.ts', 'main.js', 'main.lua', 'main.c', 'Main.java')))


def spec_modules(group=None):
    for path in sorted(HERE.glob('specs_*.py')):
        if group and path.stem != 'specs_' + group:
            continue
        spec = importlib.util.spec_from_file_location(path.stem, path)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        yield module


def specs(group=None):
    result = {}
    for module in spec_modules(group):
        for key, value in module.CASES.items():
            if key in result:
                raise ValueError('Duplicate operation ownership: ' + key)
            result[key] = value
    return result


def hosted_entries():
    return {name for module in spec_modules() for name in getattr(module, 'HOSTED', ())}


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


def continuation_helper(lang):
    """Assert after the real runner drains the Promise continuation queue."""
    return {
        'python': '''def then_equal(promise, expected, label):
    def completed(value):
        assert value == expected, "Promise result"
        print(label)
        return value
    m._subscribe(promise, completed)

''',
        'lua': '''local subscribe = require("../../async-values.c").subscribe
local function then_equal(promise, expected, label)
  subscribe(promise, function(value)
    assert(value == expected, "Promise result")
    print(label)
    return value
  end)
end
''',
        'c99': '''static Value completed(Value context, Value arguments) {
  Value value = zx_get(arguments, 0);
  if (!zx_equal(value, zx_get(context, "expected"))) {
    zxv_throw(zx("Promise result"));
  }
  zxv_print(zx_get(context, "label"));
  return value;
}
static void then_equal(Value promise, Value expected, Value label) {
  Value context = zx_props("expected", expected, "label", label);
  zx_call(zx_import("../../async-values.c", "subscribe"), promise, zxv_bind(completed, context));
}
''',
        'java': '''static void then_equal(Object promise, Object expected, String label) {
  Completion completed = (Object value) -> {
    if (!Values.equal(value, expected)) { throw new RuntimeException("Promise result"); }
    System.out.println(label);
    return value;
  };
  Library._subscribe(promise, Values.get(completed, "apply"));
}
''',
        'ts': '''function then_equal(promise: any, expected: any, label: string) {
  promise.then((value: any) => {
    if (value !== expected) { throw new Error("Promise result"); }
    print(label);
    return value;
  });
}
''',
        'js': '''function then_equal(promise, expected, label) {
  promise.then(value => {
    if (value !== expected) { throw new Error("Promise result"); }
    print(label);
    return value;
  });
}
''',
    }[lang]


def generate(entry, operations):
    global CALLBACKS
    front.CASES = {Path(entry['source']).name: operations}
    path = front.library(entry)
    folder = HERE / 'entries' / re.sub(r'[^a-zA-Z0-9_]', '_', entry['module'])
    folder.mkdir(parents=True, exist_ok=True)
    trees = [ast.parse(source) for source, _ in operations]
    CALLBACKS = callbacks.collect(trees)
    deferred = [tree.body[0] for tree in trees if isinstance(tree.body[0], ast.Expr)
                and isinstance(tree.body[0].value, ast.Call)
                and isinstance(tree.body[0].value.func, ast.Name)
                and tree.body[0].value.func.id == 'then_equal']
    if deferred and (len(deferred) != 1 or deferred[0] is not trees[-1].body[0]
                     or len(deferred[0].value.args) != 2 or operations[-1][1] is not None):
        raise ValueError('then_equal(promise, expected) must be the final operation')
    fixture_imports = sorted({tuple(ast.literal_eval(arg) for arg in node.args[:2])
                              for tree in trees for node in ast.walk(tree)
                              if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'fixture'})
    cells = any(isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'cell'
                for tree in trees for node in ast.walk(tree))
    polling = any(isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and node.func.id == 'wait_write' for tree in trees for node in ast.walk(tree))
    names = sorted({node.attr for tree in trees for node in ast.walk(tree)
                    if isinstance(node, ast.Attribute) and isinstance(node.value, ast.Name) and node.value.id == 'm'})
    bridge = ['#include <zx.h>', 'static Value is_undefined(Value value) { return zx_bool(zxv_equal(value, zxv_undefined())); }', 'static void zx_module_init(void) {', 'Value api = zx_object();', 'zx_set(api, "_isUndefined", zxv_callback(is_undefined));', 'zxv_export("_isUndefined", zx_get(api, "_isUndefined"));', 'zxv_export("_record", zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));']
    for module, name in fixture_imports:
        alias = fixture_alias(module, name)
        bridge += [f'Value {alias} = zx_import("{fixture_path(module)}", "{name}");',
                   f'zx_set(api, "{alias}", {alias});', f'zxv_export("{alias}", {alias});']
    if polling:
        bridge += [f'zx_set(api, "_sleep", zx_import("{PROCESS}", "sleep"));', 'zxv_export("_sleep", zx_get(api, "_sleep"));']
    if deferred:
        bridge += ['zx_set(api, "_subscribe", zx_import("../../async-values.c", "subscribe"));',
                   'zxv_export("_subscribe", zx_get(api, "_subscribe"));']
    if cells:
        bridge += ['zx_set(api, "_cell", zx_import("../../state.c", "cell"));',
                   'zxv_export("_cell", zx_get(api, "_cell"));']
    for name in names:
        bridge += [f'Value v_{name} = zx_import("{path}", "{name}");',
                   f'zx_set(api, "{name}", v_{name});', f'zxv_export("{name}", v_{name});']
    bridge += ['zxv_export("Library", api);', '}']
    (folder / 'binding.c').write_text('\n'.join(bridge) + '\n')
    (folder / 'java.bindings').write_text('examples.Library ./binding.c\nexamples.Values ../../../python-libs/values.c\n')
    notice = f'Generated by examples/module-libraries/generate.py; {entry["package"]}:{entry["entry"]}; modules/{entry["source"]}.'
    hosted = entry['module'] in hosted_entries()
    for lang in LANGS:
        if deferred:
            front.CASES[Path(entry['source']).name] = operations[:-1]
        code = front.body(entry, lang)
        if deferred:
            # A synchronous PASS would hide an unrun or rejected continuation.
            code = '\n'.join(code.splitlines()[:-1])
            promise, expected = [render(arg, lang) for arg in deferred[0].value.args]
            label = front.literal('PASS ' + entry['module'] + ' -> modules/' + entry['source'], lang)
            if lang == 'c99':
                expected, label = 'zx(' + expected + ')', 'zx(' + label + ')'
            code += '\nthen_equal(' + ', '.join((promise, expected, label)) + ')' + ('' if lang in ('python', 'lua') else ';')
        if lang == 'ts':
            code = re.sub(r'^(const \w+) =', r'\1: any =', code, flags=re.M)
        if lang == 'python':
            if hosted:
                code = 'def runExample():\n' + textwrap.indent(code, '    ')
            text = '# ' + notice + '\nimport binding as m\nfrom binding import _record\ndef add(a, b):\n    return a + b\n\n' + code + '\n'
        elif lang in ('ts', 'js'):
            callback = '(a: number, b: number)' if lang == 'ts' else '(a, b)'
            text = '// ' + notice + f'\nimport {{ print }} from "ziran";\nimport * as m from "{path}";\nconst add = ' + callback + ' => a + b;\nexport function main() {\n' + code + '\n}\n'
        elif lang == 'lua':
            if hosted:
                code = 'local function runExample()\n' + code + '\nend\nreturn {runExample = runExample}'
            text = '-- ' + notice + f'\nlocal m = require("{path}")\nlocal values = require("../../../python-libs/values.c")\nlocal function add(a, b) return a + b end\n' + code + '\n'
        elif lang == 'c99':
            code = code.replace(', add,', ', zxv_callback(add),')
            callback_code = callbacks.c99(CALLBACKS, render)
            text = '// ' + notice + '\n#include <zx.h>\n#include <math.h>\nstatic Value add(double a, double b) { return zx(a + b); }\n' + callback_code + 'int main(void) {\n' + code + '\nreturn 0;\n}\n'
        else:
            code, interface = callbacks.java(code, CALLBACKS, render)
            # Rewrite the module alias only in Java code, including when a
            # string literal has been split across lines by the renderer.
            code = re.sub(r'"(?:\\.|[^"\\])*"|\bm\.',
                          lambda match: 'Library.' if match[0] == 'm.' else match[0], code)
            code = code.replace('.partial(add,', '.partial(Values.add,')
            text = '// ' + notice + '\nimport examples.Library;\nimport examples.Values;\n' + interface + 'public class Main { public static void main(String[] args) {\n' + code + '\n} }\n'
        if lang in ('ts', 'js'):
            imports = ''.join('import { ' + name + ' as ' + fixture_alias(module, name) + ' } from "' + fixture_path(module) + '";\n' for module, name in fixture_imports)
            text = text.replace('export function main()', imports + 'export function main()')
        if deferred:
            helper = continuation_helper(lang)
            marker = {'python': 'def add(a, b):', 'lua': 'local function add',
                      'c99': 'int main(void)', 'java': 'public class Main {',
                      'ts': 'export function main()', 'js': 'export function main()'}[lang]
            if lang == 'java':
                interfaces = 'interface Completion { Object apply(Object value); }\n'
                text = text.replace(marker, interfaces + marker + '\n' + helper)
            else:
                text = text.replace(marker, helper + marker)
        if lang == 'lua':
            imports = ''.join('local ' + fixture_alias(module, name) + ' = require("' + fixture_path(module) + '").' + name + '\n' for module, name in fixture_imports)
            text = text.replace('local function add', imports + 'local function add')
        if cells and lang in ('ts', 'js'):
            text = text.replace('import * as m', 'import { cell } from "../../state.c";\nimport * as m')
        if cells and lang == 'lua':
            text = text.replace('local m = require', 'local cell = require("../../state.c").cell\nlocal m = require')
        if polling:
            # Completion is observed in each frontend, with at most 500 real 10ms waits.
            # This helper does not execute the operation or synthesize its result.
            helpers = {
                'python': 'def wait_write(write):\n    for attempt in range(500):\n        if write.done() or write.failed() or write.conflict():\n            return True\n        m._sleep(10)\n    return False\n\n',
                'lua': 'local sleep = require("' + PROCESS + '").sleep\nlocal function wait_write(write)\n  for attempt = 1, 500 do\n    if write.done() or write.failed() or write.conflict() then return true end\n    sleep(10)\n  end\n  return false\nend\n',
                'c99': 'static Value wait_write(Value write) {\n  for (int attempt = 0; attempt < 500; attempt++) {\n    if (zx_truth(zx_method(write, "done")) || zx_truth(zx_method(write, "failed")) || zx_truth(zx_method(write, "conflict"))) return zx_bool(1);\n    zx_call(zx_import("' + PROCESS + '", "sleep"), zx(10));\n  }\n  return zx_bool(0);\n}\n',
                'java': 'interface PendingWrite { boolean done(); boolean failed(); boolean conflict(); }\nstatic boolean wait_write(PendingWrite write) {\n  for (int attempt = 0; attempt < 500; attempt++) {\n    if (Values.equal(write.done(), true) || Values.equal(write.failed(), true) || Values.equal(write.conflict(), true)) return true;\n    Library._sleep(10);\n  }\n  return false;\n}\n',
            }
            if lang in ('ts', 'js'):
                annotation = ': any' if lang == 'ts' else ''
                helper = 'import { sleep } from "' + PROCESS + '";\nfunction wait_write(write' + annotation + ') {\n  for (let attempt = 0; attempt < 500; attempt++) {\n    if (write.done() || write.failed() || write.conflict()) return true;\n    sleep(10);\n  }\n  return false;\n}\n'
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
        if hosted:
            host_views = {name: view for spec in spec_modules() for name, view in getattr(spec, 'HOSTED_VIEWS', {}).items()}
            host_view = host_views.get(entry['module'])
            if lang == 'lua':
                imports = 'import example from "./main.lua";\nconst runExample = () => example.runExample();\n'
            else:
                name = 'runExample' if lang == 'python' else 'main'
                imports = 'import { ' + name + ' as runExample } from "./' + FILES[lang] + '";\n'
            (folder / ('host-' + lang + '.ts')).write_text('// ' + notice + '\n// Shared window lifecycle only; SDK calls and assertions remain in ' + FILES[lang] + '.\n' + imports + 'import { exampleHost' + (', ' + host_view if host_view else '') + ' } from "../../ui-host";\nexport default exampleHost(runExample' + (', ' + host_view + '()' if host_view else '') + ');\n')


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
