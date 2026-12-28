#!/usr/bin/env python3
"""Generate six ZX frontend examples from inspected module operations."""
import ast
import argparse
import callbacks
import json
from pathlib import Path
import re
from cases import CASES, LIMITS, IMPORT_CASES

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
LANGS = ('python', 'ts', 'js', 'lua', 'c99', 'java')
# module-libraries shares body() and sets a path prefix for its own entries.
PREFIX = None
TK = 'ziran/tkinter/tkinter'
CURRENT = None
CALLBACKS = {}


def inventory():
    parser = (ROOT / 'src/compiler/frontends/python/parser.c').read_text()
    table = parser.split('static const char *stdlib_module(const char *module) {', 1)[1].split('for (size_t i', 1)[0]
    entries = re.findall(r'\{"([^"\\]+)", "([^"\\]+)"\}', table)
    # The public package re-exports the native parser through a private import.
    entries = [('urllib.parse' if name == '_urllib_parse' else name, source)
               for name, source in entries]
    # The re intrinsic uses python-re through the compiler's $stringRegex
    # dependency. Keep its original example position and six clients.
    if 're' not in dict(entries) and '{"$stringRegex", "python-re/re.c"}' in parser:
        entries.insert(entries.index(('pathlib', 'python-pathlib/pathlib.c')), ('re', 'python-re/re.c'))
    # These package examples also exercise aliases resolved outside the table.
    entries.extend((name, source) for name, source in (
        ('collections', 'python-collections/collections.c'),
        ('_collections', 'python-collections/collections.c'),
        ('operator', 'python-itertools/operator.c'),
        ('_operator', 'python-itertools/operator.c'),
        ('difflib', 'python-difflib/difflib.c'),
    ) if name not in dict(entries))
    entries.extend([('builtins.buffers', 'python/buffers.c'), ('builtins.io', 'python/builtin_io.c'), ('builtins.exceptions', 'python/exceptions.c'), ('builtins.slices', 'python/slices.c'), ('builtins.descriptors', 'python/descriptors.c'), ('builtins.dictionary', 'python/dictionary.c'), ('builtins.floats', 'python/floats.c'), ('builtins.system', 'python/system.c')])
    entries.append(('builtins.string_methods', 'python/string_methods.c'))
    # Python exposes the C99 special functions through the math intrinsic.
    entries.append(('math', 'python/special_math.c'))
    # Some SDK entries already have six-language examples in module-libraries.
    shared = {(row['package'], row['entry'], row['source']) for row in
              json.loads((HERE.parent / 'module-libraries/inventory.json').read_text())}
    result = []
    for name, source in entries:
        package = json.loads((ROOT / 'modules' / source.split('/')[0] / 'zx-package.json').read_text())
        matches = [key for key, val in package['entries'].items() if val.get('source') == source.split('/', 1)[1] and val.get('kind') == 'library']
        if len(matches) != 1:
            raise ValueError(f'{name}: missing or ambiguous manifest entry {matches}')
        if (package['name'], matches[0], source) in shared:
            continue
        if Path(source).name not in CASES:
            raise ValueError(f'Add real operations for new import {name}: {source}')
        result.append(dict(module=name, source=source, package=package['name'], entry=matches[0], limit=LIMITS.get(name)))
    sources = {row['source'] for row in result}
    for directory in {source.split('/')[0] for source in sources}:
        package = json.loads((ROOT / 'modules' / directory / 'zx-package.json').read_text())
        missing = [key for key, value in package['entries'].items()
                   if value.get('kind') == 'library' and directory + '/' + value['source'] not in sources
                   and (package['name'], key, directory + '/' + value['source']) not in shared]
        if missing:
            raise ValueError(f'Uninventoried SDK entries in {directory}: {missing}')
    return result


def library(entry):
    """Import a library by its package entry."""
    return PREFIX + entry['source'] if PREFIX else entry['package'] + '/' + entry['entry']


def literal(x, lang):
    if x is None:
        return {'python': 'None', 'lua': 'values.nullValue', 'c99': 'zx_null()'}.get(lang, 'null')
    if isinstance(x, bool):
        return str(x) if lang == 'python' else ('zx_bool(%d)' % x if lang == 'c99' else str(x).lower())
    if lang == 'java' and isinstance(x, str) and len(json.dumps(x, ensure_ascii=False)) > 32:
        # Keep generated literals below clang-format's split threshold. Repeated
        # splitting of a long Java concatenation otherwise changes a second pass.
        parts, part = [], ''
        for char in x:
            if len(json.dumps(part + char, ensure_ascii=False)) > 32:
                parts.append(json.dumps(part, ensure_ascii=False))
                part = ''
            part += char
        parts.append(json.dumps(part, ensure_ascii=False))
        return '(' + ' + '.join(parts) + ')'
    text = json.dumps(x, ensure_ascii=False)
    if isinstance(x, str) and lang in ('c99', 'lua'):
        # JSON's control-code Unicode escapes are not C99 or Lua literals.
        # Three digits also prevent a following digit from joining the escape.
        text = re.sub(r'\\u00([01][0-9a-f])',
                      lambda match: '\\' + format(int(match[1], 16),
                                                 '03o' if lang == 'c99' else '03d'), text)
    return text


def render(node, lang):
    callback = callbacks.expression(node, lang, CALLBACKS, render)
    if callback is not None:
        return callback
    if isinstance(node, ast.Compare) and len(node.ops) == 1 and isinstance(node.ops[0], (ast.Eq, ast.NotEq)):
        left, right = render(node.left, lang), render(node.comparators[0], lang)
        negate = isinstance(node.ops[0], ast.NotEq)
        if lang == 'c99':
            return 'zx_bool(' + ('!' if negate else '') + 'zx_equal(' + left + ', ' + right + '))'
        if lang == 'java':
            return ('!' if negate else '') + 'Values.equal(' + left + ', ' + right + ')'
        op = ('~=' if negate else '==') if lang == 'lua' else ('!=' if negate else '==') if lang == 'python' else ('!==' if negate else '===')
        return '(' + left + ' ' + op + ' ' + right + ')'
    if isinstance(node, ast.Constant):
        return literal(node.value, lang)
    if (isinstance(node, ast.UnaryOp) and isinstance(node.op, (ast.USub, ast.UAdd))
            and isinstance(node.operand, ast.Constant)
            and type(node.operand.value) in (int, float)):
        value = node.operand.value
        return literal(-value if isinstance(node.op, ast.USub) else value, lang)
    if isinstance(node, ast.Name):
        return 'Values.add' if lang == 'java' and node.id == 'add' else node.id
    if (isinstance(node, ast.Compare) and len(node.ops) == 1
            and isinstance(node.ops[0], (ast.Is, ast.IsNot))
            and isinstance(node.comparators[0], ast.Constant)
            and node.comparators[0].value is None):
        value, null = render(node.left, lang), literal(None, lang)
        negate = isinstance(node.ops[0], ast.IsNot)
        if lang in ('c99', 'java'):
            equal = f'zx_equal({value}, {null})' if lang == 'c99' else f'Values.equal({value}, {null})'
            result = ('!' if negate else '') + equal
            return f'zx_bool({result})' if lang == 'c99' else result
        op = {'python': 'is not' if negate else 'is',
              'lua': '~=' if negate else '==',
              'ts': '!==' if negate else '===',
              'js': '!==' if negate else '==='}[lang]
        return f'({value} {op} {null})'
    if isinstance(node, ast.List):
        items = ', '.join(render(x, lang) for x in node.elts)
        return {'c99': f'zx_list({items})' if node.elts else 'zx_array()', 'lua': f'table.array({items})', 'java': f'Values.array({items})'}.get(lang, '[' + items + ']')
    if isinstance(node, ast.Dict):
        pairs = [(render(k, lang), render(v, lang)) for k, v in zip(node.keys, node.values)]
        if lang == 'c99':
            return 'zx_props(' + ', '.join(x for p in pairs for x in p) + ')' if pairs else 'zx_object()'
        if lang == 'java':
            return 'Values.record(' + ', '.join(x for p in pairs for x in p) + ')'
        if lang == 'lua':
            return 'table.torecord({' + ', '.join('[' + k + '] = ' + v for k, v in pairs) + '})'
        return '{' + ', '.join(k + ': ' + v for k, v in pairs) + '}'
    if isinstance(node, ast.Attribute):
        obj = render(node.value, lang)
        if lang == 'python' and CURRENT['module'] == 'builtins.exceptions' and obj == 'm' and node.attr == 'types':
            return 'm'
        if lang == 'c99':
            if isinstance(node.value, ast.Name) and obj in ('m', 'tk'):
                target = library(CURRENT) if obj == 'm' else TK
                return f'zx_import("{target}", "{node.attr}")'
            return f'zx_get({obj}, "{node.attr}")'
        if lang == 'java' and isinstance(node.value, ast.Name) and any(node.value.id == argument.arg for _, _, callback in CALLBACKS.values() for argument in callback.args.args):
            return 'Values.get(' + obj + ', ' + json.dumps(node.attr) + ')'
        if lang == 'java' and node.attr == 'new':
            return obj + '.create'
        return obj + '.' + node.attr
    if isinstance(node, ast.Subscript):
        obj, key = render(node.value, lang), render(node.slice, lang)
        if lang == 'c99':
            return f'zx_get({obj}, {key})'
        if lang == 'java':
            return f'Values.get({obj}, {key})'
        if lang == 'lua':
            return f'values.get({obj}, {key})'
        return f'{obj}[{key}]'
    if isinstance(node, ast.Call):
        args = [render(x, lang) for x in node.args]
        if isinstance(node.func, ast.Name) and node.func.id == 'raw':
            return {'python': 'bytes', 'c99': 'zxv_new_bytes', 'java': 'Values.bytes', 'lua': 'values.bytes'}.get(lang, 'new Uint8Array') + '(' + ', '.join(args) + ')'
        if isinstance(node.func, ast.Name) and node.func.id == 'map_size':
            value = args[0]
            if lang == 'python':
                return 'len(' + value + ')'
            if lang == 'c99':
                return 'zx_get(' + value + ', "size")'
            if lang == 'java':
                return 'Values.get(' + value + ', "size")'
            if lang == 'lua':
                return 'values.get(' + value + ', "size")'
            return value + '.size'
        if isinstance(node.func, ast.Name) and node.func.id == 'map_item':
            value, key = args
            if lang == 'python':
                return value + '[' + key + ']'
            if lang == 'c99':
                return 'zx_method(' + value + ', "get", ' + key + ')'
            if lang == 'java':
                return value + '.get(' + key + ')'
            if lang == 'lua':
                return 'values.mapGet(' + value + ', ' + key + ')'
            return value + '.get(' + key + ')' + ('!' if lang == 'ts' else '')
        if isinstance(node.func, ast.Name) and node.func.id == 'next_item':
            if lang == 'python':
                return 'next(' + args[0] + ')'
            if lang == 'c99':
                return 'zx_get(zx_method(' + args[0] + ', "next"), "value")'
            if lang == 'java':
                return 'Values.get(' + args[0] + '.next(), "value")'
            return '(' + args[0] + '.next().value as any)' if lang == 'ts' else args[0] + '.next().value'
        if lang == 'c99':
            if isinstance(node.func, ast.Attribute) and not (isinstance(node.func.value, ast.Name) and node.func.value.id in ('m', 'tk')):
                return 'zx_method(' + ', '.join([render(node.func.value, lang), literal(node.func.attr, lang)] + args) + ')'
            func = render(node.func, lang)
            return 'zx_call(' + ', '.join([func] + args) + ')'
        return render(node.func, lang) + '(' + ', '.join(args) + ')'
    raise ValueError(ast.dump(node))


def operations(entry, lang=None):
    module = entry['module']
    if module == 'itertools' and lang == 'python':
        # Python exposes a lazy iterator. The SDK finite export returns an array.
        return [('list(m.combinations([1, 2, 3], 2))[2][1]', 3)]
    if module not in IMPORT_CASES:
        return CASES[Path(entry['source']).name]
    if lang != 'python':
        return IMPORT_CASES[module]
    if module == 'dateutil.relativedelta':
        return [('start = civil_date(2024, 1, 31)', None),
                ('delta = m.relativedelta(months=1)', None),
                ('(start + delta).isoformat()', '2024-02-29')]
    return [(source.replace('m._' + module + '.', 'm.'), expected)
            for source, expected in IMPORT_CASES[module]]


def body(entry, lang):
    global CURRENT
    CURRENT = entry
    out = []
    for source, expected in operations(entry, lang):
        if lang == 'lua' and Path(entry['source']).name == 'dictionary.c':
            # Lua reads null as nil, so it cannot store Python's None.
            source = source.replace('__setitem__(7, None)', '__setitem__(7, "none")')
            source = source.replace('.get(7) is None', '.get(7) == "none"')
        node = ast.parse(source).body[0]
        if lang == 'python' and entry['module'] == 'dateutil.relativedelta':
            out.append(source if expected is None else f'assert {source} == {expected!r}')
            continue
        if isinstance(node, ast.Assign):
            decl = {'python': '', 'lua': 'local ', 'c99': 'Value ', 'java': 'var '}.get(lang, 'const ')
            target = node.targets[0]
            if isinstance(target, ast.Name):
                line = decl + target.id + ' = ' + render(node.value, lang)
            elif isinstance(target, (ast.Attribute, ast.Subscript)):
                obj = render(target.value, lang)
                key = literal(target.attr, lang) if isinstance(target, ast.Attribute) else render(target.slice, lang)
                value = render(node.value, lang)
                if lang == 'c99':
                    line = f'zx_set({obj}, {key}, {value})'
                elif lang == 'java':
                    line = f'Values.set({obj}, {key}, {value})'
                elif lang == 'lua':
                    line = f'values.Values.set({obj}, {key}, {value})'
                else:
                    line = render(target, lang) + ' = ' + value
            else:
                raise ValueError('Unsupported example assignment target: ' + ast.dump(target))
        elif expected is None:
            line = render(node.value, lang)
        else:
            actual, want = render(node.value, lang), literal(expected, lang)
            if lang == 'python':
                line = f'assert {actual} == {want}, {literal(source, lang)}'
            elif lang == 'lua':
                line = f'assert({actual} == {want}, {literal(source, lang)})'
            elif lang == 'c99':
                line = f'if (!zx_equal({actual}, {want})) {{ zxv_print(zx("FAIL {entry["module"]}: assertion")); return 1; }}'
            else:
                condition = f'Values.equal({actual}, {want})' if lang == 'java' else f'{actual} == {want}'
                label = source.split('(', 1)[0] if entry['module'] == 'tkinter.messagebox' else source
                line = f'if (!({condition})) {{ throw new ' + ('RuntimeException' if lang == 'java' else 'Error') + '(' + literal(label, lang) + '); }'
        if expected is not None and Path(entry['source']).name == 'numpy_linalg.c':
            condition = {
                'python': f'abs({actual} - ({want})) < 1e-9',
                'lua': f'math.abs({actual} - ({want})) < 1e-9',
                'c99': f'fabs(zx_number({actual}) - ({want})) < 1e-9',
            }.get(lang, f'Math.abs({actual} - ({want})) < 1e-9')
            if lang == 'python':
                line = f'assert {condition}'
            elif lang == 'lua':
                line = f'assert({condition})'
            elif lang == 'c99':
                line = f'if (!({condition})) {{ return 1; }}'
            else:
                line = 'if (!(' + condition + ')) { throw new ' + ('RuntimeException' if lang == 'java' else 'Error') + '("determinant"); }'
        out.append(line + ('' if lang in ('python', 'lua') else ';'))
    label = 'PASS ' + entry['module'] + ' -> modules/' + entry['source']
    out.append({'python': f'print({literal(label, lang)})', 'lua': f'print({literal(label, lang)})', 'c99': f'zxv_print(zx({literal(label, lang)}));', 'java': f'System.out.println({literal(label, lang)});'}.get(lang, f'print({literal(label, lang)});'))
    return '\n'.join(out)


def generate():
    global CALLBACKS
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', action='append')
    parser.add_argument('--aggregate', action='store_true', help='Also rebuild complete programs with a module filter')
    args = parser.parse_args()
    entries = inventory()
    if args.module and set(args.module) - {entry['module'] for entry in entries}:
        parser.error('Unknown module filter')
    generated = HERE / 'entries'
    generated.mkdir(exist_ok=True)
    for entry in entries:
        if args.module and entry['module'] not in args.module:
            continue
        folder = generated / entry['module'].replace('.', '_')
        folder.mkdir(exist_ok=True)
        trees = [ast.parse(src) for src, _ in operations(entry)]
        CALLBACKS = callbacks.collect(trees)
        exports = sorted({n.attr for tree in trees for n in ast.walk(tree) if isinstance(n, ast.Attribute) and isinstance(n.value, ast.Name) and n.value.id == 'm'})
        bridge = ['#include <zx.h>', 'static void zx_module_init(void) {', 'Value api = zx_object();']
        for export in exports:
            bridge.append(f'zx_set(api, "{export}", zx_import("{library(entry)}", "{export}"));')
        bridge.extend(['zxv_export("Library", api);', '}'])
        if Path(entry['source']).name == 'pil.c':
            bridge = ['#include <zx.h>', 'static void zx_module_init(void) {', f'Value image = zx_import("{library(entry)}", "Image");', 'Value api = zx_props("create", zx_get(image, "new"));', 'zxv_export("Library", zx_props("Image", api));', '}']
        (folder / 'binding.c').write_text('\n'.join(bridge) + '\n')
        uses_tk = entry['module'] == 'tkinter.ttk'
        (folder / 'java.bindings').write_text('examples.Library ./binding.c\nexamples.Values ../../values.c\n' + ('examples.Tk ../../tk.c\n' if uses_tk else ''))
        for lang in LANGS:
            code = body(entry, lang)
            kind = 'Python builtin surface' if entry['module'].startswith('builtins.') else 'Python import'
            provenance = f'Generated by examples/python-libs/generate.py. {kind} {entry["module"]}; {entry["package"]}:{entry["entry"]}; modules/{entry["source"]}.'
            path = library(entry)
            if lang == 'python':
                text = '# ' + provenance + '\nimport ' + ('builtins' if entry['module'].startswith('builtins.') else entry['module']) + ' as m\nimport tkinter as tk\n\ndef add(a, b):\n    return a + b\n\n' + code + '\n'
                if entry['module'] in ('builtins.dictionary', 'builtins.system', 'builtins.string_methods'):
                    text = text.replace('import builtins as m', 'from binding import Library as m')
                if entry['module'] == 'dateutil.relativedelta':
                    text = text.replace('import tkinter as tk', 'from datetime import date as civil_date')
                filename = 'main.py'
            elif lang in ('ts', 'js'):
                text = '// ' + provenance + f'\nimport {{ print }} from "ziran";\nimport * as m from "{path}";\nimport * as tk from "{TK}";\nconst add = (a, b) => a + b;\nexport function main() {{\n' + code + '\n}\n'
                if lang == 'ts':
                    text = text.replace('const add = (a, b)', 'const add = (a: number, b: number)')
                filename = 'main.' + lang
            elif lang == 'lua':
                text = '-- ' + provenance + f'\nlocal m = require("{path}")\nlocal tk = require("{TK}")\nlocal values = require("../../values.c")\nlocal function add(a, b) return a + b end\n' + code + '\n'
                filename = 'main.lua'
            elif lang == 'c99':
                code = code.replace('zx_call(zx_import("' + path + '", "partial"), add,', 'zx_call(zx_import("' + path + '", "partial"), zxv_callback(add),')
                text = '// ' + provenance + '\n#include <zx.h>\n#include <math.h>\nstatic Value add(double a, double b) { return zx(a + b); }\n' + callbacks.c99(CALLBACKS, render) + 'int main(void) {\n' + code + '\nreturn 0;\n}\n'
                filename = 'main.c'
            else:
                code = re.sub(r'\bm\.', 'Library.', code)
                code = re.sub(r'\btk\.', 'Tk.', code)
                code = code.replace('Library.partial(add,', 'Library.partial(Values.add,')
                code, interface = callbacks.java(code, CALLBACKS, render)
                text = '// ' + provenance + '\nimport examples.Library;\nimport examples.Values;\nimport examples.Tk;\n' + interface + 'public class Main { public static void main(String[] args) {\n' + code + '\n} }\n'
                filename = 'Main.java'
            if not uses_tk:
                text = '\n'.join(line for line in text.split('\n') if not (
                    line == 'import tkinter as tk' or line == 'import examples.Tk;' or
                    line.startswith('import * as tk from ') or line.startswith('local tk = require(')))
            (folder / filename).write_text(text)
    (HERE / 'inventory.json').write_text(json.dumps(entries, indent=2) + '\n')
    from aggregate import write
    if not args.module or args.aggregate:
        write(entries)
    print(f'Generated {len(entries)} imports × {len(LANGS)} frontends')


if __name__ == '__main__':
    generate()
