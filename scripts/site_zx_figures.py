"""Draw the ZX specification figures from images decoded by `ziran inspect`.

The specification's reference vector and a one-function TypeScript library,
compiled by the current compiler, supply every byte, offset, name and label.
A field-by-field walk of each image must agree with `inspect --graph` on every
table boundary, function record and instruction before a figure is drawn.
"""

import json
import os
import re
import subprocess
import tempfile
from html import escape
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIBRARY = 'export function add(a: number, b: number): number {\n  return a + b;\n}\n'
MARKER = re.compile(r'<!-- zx-figure: ([a-z]+) -->')
NONE = 0xFFFFFFFF
NOUNS = {
    'Text': 'string', 'Bytes': 'blob', 'Signatures': 'signature', 'Imports': 'import',
    'Modules': 'module', 'Functions': 'function', 'Resources': 'resource', 'Locations': 'location',
}
SECTIONS = {
    'Header': ['Header'],
    'Literals, signatures and imports': ['Text', 'Bytes', 'Signatures', 'Imports'],
    'Modules': ['Modules'],
    'Functions': ['Functions'],
    'Resources': ['Resources'],
    'Entry and locations': ['Entry', 'Locations'],
}


def compiler() -> Path:
    build = Path(os.environ.get('BUILD_DIR', 'build'))
    tool = (build if build.is_absolute() else ROOT / build) / 'ziran-compile'
    if not tool.is_file():
        raise SystemExit(f'{tool} is missing; build it with make build/ziran-compile')
    return tool


def run(*arguments) -> str:
    result = subprocess.run([compiler(), *arguments], capture_output=True, text=True,
                            env={**os.environ, 'ZIRAN_ROOT': str(ROOT)})
    if result.returncode:
        raise SystemExit(f'ziran-compile {arguments[0]} failed: {result.stderr.strip()}')
    return result.stdout


def inspect(path: Path) -> dict:
    return json.loads(run('inspect', path, '--graph'))


def plural(count: int, noun: str, many: str | None = None) -> str:
    return f'{count} {noun if count == 1 else many or noun + "s"}'


def quoted(text: str) -> str:
    return f'“{text}”'


class Image:
    """One decoded image: each field with its width, table and decoded value."""

    def __init__(self, name: str, data: bytes, info: dict):
        self.name, self.data, self.info, self.graph = name, data, info, info['graph']
        self.words: list[dict] = []
        self.tables: list[tuple[str, int, int]] = []
        self.strings: list[int] = []
        self.exports: list[int] = []
        self.functions: list[int] = []
        self.instructions: list[dict] = []
        self.at = 0
        self.walk()
        self.check()

    def read(self, table: str, field: str, label, size: int = 4) -> int:
        value = int.from_bytes(self.data[self.at:self.at + size], 'little')
        self.words.append({'offset': self.at, 'table': table, 'field': field,
                           'value': label(value) if callable(label) else label, 'size': size})
        self.at += size
        return value

    def count(self, table: str, noun: str) -> int:
        return self.read(table, 'count', lambda n: plural(n, noun))

    def text(self, index: int) -> str:
        return quoted(self.graph['text'][index])

    def signature(self, index: int) -> str:
        entry = self.graph['signatures'][index]
        return f'({", ".join(entry["parameters"])}) → {entry["result"]}'

    def slot(self, value: int, kind: str) -> str:
        return f'{kind} none' if value == NONE else f'{kind} slot {value}'

    def table(self, name: str, body) -> None:
        start = self.at
        body()
        self.tables.append((name, start, self.at))

    def walk(self) -> None:
        info = self.info
        self.table('Header', lambda: (
            self.read('Header', 'magic', lambda _: info['format']),
            self.read('Header', 'revision', lambda v: f'revision {v}'),
            self.read('Header', 'total bytes', lambda v: f'{v} bytes'),
            self.read('Header', 'features', lambda v: f'features {v}'),
        ))
        self.table('Text', self.walk_text)
        self.table('Bytes', self.walk_bytes)
        self.table('Signatures', self.walk_signatures)
        if self.info['version'] >= 2:
            self.table('Descriptors', self.walk_descriptors)
        self.table('Imports', self.walk_imports)
        self.table('Modules', self.walk_modules)
        self.table('Functions', self.walk_functions)
        self.table('Resources', self.walk_resources)
        self.table('Entry', lambda: (
            self.read('Entry', 'root', lambda v: f'root module {v}'),
            self.read('Entry', 'program', lambda v: self.slot(v, 'program')),
            self.read('Entry', 'view', lambda v: self.slot(v, 'view')),
        ))
        self.table('Locations', self.walk_locations)
        features = int.from_bytes(self.data[12:16], 'little')
        if features & 16:
            self.table('Parents', self.walk_parents)
        if features & 32:
            self.table('Lines', self.walk_lines)

    def walk_parents(self) -> None:
        for _ in range(self.count('Parents', 'parent')):
            self.read('Parents', 'kind', lambda n: f'kind {n}')
            self.read('Parents', 'initializer', lambda n: f'init fn {n}')
            self.read('Parents', 'base', lambda n: f'kind {n}' if n else 'none')
            for _ in range(self.read('Parents', 'names', lambda n: plural(n, 'name'))):
                self.read('Parents', 'name', self.text)

    def walk_lines(self) -> None:
        size = self.read('Lines', 'length', lambda n: plural(n, 'byte'))
        for start in range(0, size, 4):
            self.read('Lines', 'payload', 'source lines', min(4, size - start))
        padding = (-size) % 4
        if padding and self.read('Lines', 'padding', 'zero padding', padding):
            raise SystemExit(f'{self.name}: nonzero line padding')

    def walk_text(self) -> None:
        for string in range(self.count('Text', NOUNS['Text'])):
            self.strings.append(self.at)
            tagged = self.read('Text', 'units', lambda n: f'{n >> 1} units · {"UTF-16" if n & 1 else "ASCII"}')
            units, width = tagged >> 1, 2 if tagged & 1 else 1
            encoding = 'utf-16-le' if width == 2 else 'ascii'
            size = width * units
            payload = self.data[self.at:self.at + size]
            if payload.decode(encoding, 'surrogatepass') != self.graph['text'][string]:
                raise SystemExit(f'{self.name}: text {string} differs from inspect')
            for first in range(0, size, 4):
                chunk = payload[first:first + 4].decode(encoding, 'surrogatepass')
                padded = ' + zero padding' if first + 4 > size else ''
                self.read('Text', 'UTF-16' if width == 2 else 'ASCII', quoted(chunk) + padded)

    def walk_bytes(self) -> None:
        for _ in range(self.count('Bytes', NOUNS['Bytes'])):
            size = self.read('Bytes', 'length', lambda n: plural(n, 'byte'))
            for _ in range((size + 3) // 4):
                self.read('Bytes', 'payload', 'bytes')

    def walk_signatures(self) -> None:
        for index in range(self.count('Signatures', NOUNS['Signatures'])):
            entry = self.graph['signatures'][index]
            for parameter in range(self.read('Signatures', 'parameters', lambda n: plural(n, 'param'))):
                self.read('Signatures', 'type', entry['parameters'][parameter])
            self.read('Signatures', 'result', f'→ {entry["result"]}')
            self.read('Signatures', 'convention', lambda v: f'convention {v}')

    def walk_descriptors(self) -> None:
        """The rev-2 public type records: a count, then that many raw words."""
        records = self.read('Descriptors', 'count', lambda n: plural(n, 'record'))
        info = self.info.get('descriptors')
        if records:
            if not info or info['count'] != records:
                raise SystemExit(f'{self.name}: descriptor count differs from inspect')
            for _ in range(info['words']):
                self.read('Descriptors', 'record', 'type word')
        elif info:
            raise SystemExit(f'{self.name}: inspect reports descriptors the image lacks')

    def walk_imports(self) -> None:
        for _ in range(self.count('Imports', NOUNS['Imports'])):
            for field in ('interface', 'operation', 'abiVersion'):
                self.read('Imports', field, self.text)
            self.read('Imports', 'signature', self.signature)

    def walk_modules(self) -> None:
        for index in range(self.count('Modules', NOUNS['Modules'])):
            module = self.graph['modules'][index]
            self.read('Modules', 'identity', lambda v: f'identity {self.text(v)}')
            self.read('Modules', 'initializer', lambda v: f'init fn {v}')
            for _ in range(self.read('Modules', 'dependencies', lambda n: plural(n, 'dep'))):
                self.read('Modules', 'dependency', lambda v: f'module {v}')
            for slot in range(self.read('Modules', 'globals', lambda n: plural(n, 'global'))):
                self.read('Modules', 'type', module['globals'][slot])
            for export in range(self.read('Modules', 'exports', lambda n: plural(n, 'export'))):
                self.exports.append(self.at)
                name = self.read('Modules', 'name', self.text)
                if self.graph['text'][name] != module['exports'][export]['name']:
                    raise SystemExit(f'{self.name}: export {export} differs from inspect')
                self.read('Modules', 'slot', lambda v: f'slot {v}')
                if self.info['version'] >= 2:
                    self.read('Modules', 'descriptor',
                              lambda v: 'none' if v == NONE else f'descriptor word {v}')
                else:
                    self.read('Modules', 'callable', lambda v: 'none' if v == NONE else self.signature(v))

    def walk_functions(self) -> None:
        for index in range(self.count('Functions', NOUNS['Functions'])):
            function = self.graph['functions'][index]
            self.functions.append(self.at)
            length = self.read('Functions', 'byte length', lambda n: f'{n} bytes')
            finish = self.at + length
            self.read('Functions', 'owner', lambda v: f'module {v}')
            self.read('Functions', 'name', lambda v: f'name {self.text(v)}')
            self.read('Functions', 'signature', self.signature)
            self.read('Functions', 'captures', lambda n: plural(n, 'capture'))
            for block in range(self.read('Functions', 'blocks', lambda n: plural(n, 'block'))):
                details = function['blocks'][block]
                for parameter in range(self.read_count('block params')):
                    self.read('Functions', 'type', details['parameters'][parameter]['type'], 1)
                count = self.read_count('instructions')
                for instruction in details['instructions'][:count]:
                    self.walk_instruction(function, instruction)
                padding = (-self.at) % 4
                if padding and self.read('Functions', 'padding', lambda _: 'zero padding', padding):
                    raise SystemExit(f'{self.name}: nonzero block padding')
            if self.at != finish:
                raise SystemExit(f'{self.name}: incorrect function length')

    def read_count(self, field):
        value = shift = 0
        while True:
            byte = self.read('Functions', field, lambda n: f'{field} count byte {n}', 1)
            value |= (byte & 127) << shift
            if not byte & 128:
                return value
            shift += 7

    def walk_instruction(self, function: dict, instruction: dict) -> None:
        if self.at != instruction['offset']:
            raise SystemExit(f'{self.name}: instruction at {self.at} but inspect reports {instruction["offset"]}')
        header = self.read('Functions', 'instruction', instruction['op'], 2)
        if header & 127 != instruction['opcode'] or (header >> 12) & 3 == 3:
            raise SystemExit(f'{self.name}: opcode at {instruction["offset"]} differs from inspect')
        width = 1 << ((header >> 12) & 3)
        count = header >> 14
        if count == 3:
            count = shift = 0
            while True:
                byte = self.read('Functions', 'extended count', lambda n: f'count byte {n}', 1)
                count |= (byte & 127) << shift
                if not byte & 128:
                    break
                shift += 7
        prefix = self.at - instruction['offset']
        stored = [self.read('Functions', 'operand', lambda v: f'stored {v}', width) for _ in range(count)]
        if self.at != instruction['offset'] + instruction['size'] or count != len(instruction['operands']):
            raise SystemExit(f'{self.name}: compact instruction differs from inspect')
        self.instructions.append({**instruction, 'function': function, 'count': count,
                                  'bytes': self.data[instruction['offset']:self.at],
                                  'values': instruction['operands'], 'stored': stored,
                                  'width': width, 'prefix': prefix})

    def walk_resources(self) -> None:
        for _ in range(self.count('Resources', NOUNS['Resources'])):
            self.read('Resources', 'mime', self.text)
            self.read('Resources', 'payload', lambda v: f'blob {v}')

    def walk_locations(self) -> None:
        for _ in range(self.count('Locations', NOUNS['Locations'])):
            for field in ('function', 'block', 'instruction'):
                self.read('Locations', field, lambda v, field=field: f'{field} {v}')
            self.read('Locations', 'file', self.text)
            self.read('Locations', 'line', lambda v: f'line {v}')
            self.read('Locations', 'column', lambda v: f'column {v}')
            for _ in range(self.read('Locations', 'bindings', lambda n: plural(n, 'binding'))):
                self.read('Locations', 'name', self.text)
                self.read('Locations', 'value', lambda v: f'v{v}')

    def check(self) -> None:
        """Every boundary must match the reader's own report of the image."""
        info = self.info
        if self.data[:4].decode('ascii') != info['format'] or self.words[1]['value'] != f'revision {info["version"]}':
            raise SystemExit(f'{self.name}: header differs from inspect')
        if self.at != len(self.data) or int.from_bytes(self.data[8:12], 'little') != len(self.data):
            raise SystemExit(f'{self.name}: walk ended at {self.at} of {len(self.data)} bytes')
        spans = {name: (start, end) for name, start, end in self.tables}
        for section in info['sections']:
            parts = SECTIONS[section['name']]
            last = self.tables[-1][0] if parts[-1] == 'Locations' else parts[-1]
            span = (spans[parts[0]][0], spans[last][1])
            if span != (section['offset'], section['offset'] + section['size']):
                raise SystemExit(f'{self.name}: {section["name"]} spans {span}, inspect reports {section}')
        reported = [function['offset'] for function in info['functionTable']]
        if self.functions != reported:
            raise SystemExit(f'{self.name}: function records at {self.functions}, inspect reports {reported}')

    def end(self, table: str) -> int:
        return next(end for name, _, end in self.tables if name == table)

    def word(self, offset: int) -> dict:
        return next(word for word in self.words if word['offset'] == offset)

    def value_type(self, function: dict, value: int) -> str:
        for block in function['blocks']:
            for parameter in block['parameters']:
                if parameter['id'] == value:
                    return parameter['type']
            for instruction in block['instructions']:
                if instruction.get('result') == value:
                    return instruction['type']
        raise SystemExit(f'{self.name}: value {value} is not defined in {function["name"]}')


def hexbytes(data: bytes) -> str:
    return ''.join(f'<span>{byte:02x}</span>' for byte in data)


def key(table: str) -> str:
    return f'zx-k-{table.lower()}'


def cell(image: Image, word: dict, field: bool = False, tag: str = 'span') -> str:
    offset = word['offset']
    caption = f'<small>{escape(word["field"])}</small>' if field else ''
    return (f'<{tag} class="zx-cell {key(word["table"])}">{caption}'
            f'<code>{hexbytes(image.data[offset:offset + word["size"]])}</code>'
            f'<b>{escape(word["value"])}</b></{tag}>')


def word_map(image: Image) -> str:
    rows = []
    for start in range(0, len(image.data), 16):
        cells = ''.join(cell(image, word, tag='td') for word in image.words
                        if start <= word['offset'] < start + 16)
        rows.append(f'<tr><th scope="row">{start:#04x}</th>{cells}</tr>')
    legend = ''.join(
        f'<li class="{key(name)}"><b>{name}</b> {start}–{end - 1}</li>'
        for name, start, end in image.tables)
    return (f'<figure class="zx-figure"><div class="zx-scroll"><table class="zx-words">'
            f'<caption>{escape(image.name)}, {len(image.data)} bytes, {image.info["format"]} '
            f'revision {image.info["version"]}</caption><tbody>{"".join(rows)}</tbody></table></div>'
            f'<ol class="zx-legend">{legend}</ol></figure>')


def record(image: Image, title: str, offsets: list[int]) -> str:
    cells = ''.join(cell(image, image.word(offset), field=True) for offset in offsets)
    return (f'<div class="zx-record"><p><b>{escape(title)}</b> '
            f'<span>{escape(image.name)} @ {offsets[0]:#x}</span></p>'
            f'<div class="zx-cells">{cells}</div></div>')


def span(image: Image, start: int, end: int) -> list[int]:
    return [word['offset'] for word in image.words if start <= word['offset'] < end]


def records(reference: Image, library: Image) -> str:
    export = library.exports[0]
    name = library.graph['text'].index(library.graph['modules'][0]['exports'][0]['name'])
    strings = [*library.strings, library.end('Text')]
    functions = [*reference.functions, reference.end('Functions')]
    function = quoted(reference.graph['functions'][0]['name'])
    return ('<figure class="zx-figure zx-records-figure">'
            + record(library, f'Text {library.text(name)}', span(library, strings[name], strings[name + 1]))
            + record(library, f'Export {library.text(name)}', span(library, export, export + 12))
            + record(reference, f'Function {function}', span(reference, functions[0], functions[1]))
            + '</figure>')


def instruction(image: Image, op: str) -> str:
    entry = next(item for item in image.instructions if item['op'] == op)
    data, opcode, kind = entry['bytes'], entry['opcode'], entry['type']
    parts = [
        ('bits 0–6 / 7–11 / 12–13 / 14–15', data[:2],
         f'opcode {opcode} · type {kind} · width {entry["width"]} · {entry["count"]} operands', 'zx-k-opcode'),
    ]
    for index, value in enumerate(entry['values']):
        offset = entry['prefix'] + entry['width'] * index
        label = f'v{value} {image.value_type(entry["function"], value)}'
        if 12 <= opcode <= 26:
            label += f' · distance {entry["stored"][index]}'
        parts.append((f'operand {index + 1}', data[offset:offset + entry['width']],
                      label, 'zx-k-operand'))
    cells = ''.join(f'<span class="zx-cell {style}"><small>{field}</small>'
                    f'<code>{hexbytes(chunk)}</code><b>{escape(label)}</b></span>'
                    for field, chunk, label, style in parts)
    result = f' → v{entry["result"]}' if 'result' in entry else ''
    return (f'<div class="zx-record"><p><b>{escape(op)}{escape(result)}</b> '
            f'<span>{escape(image.name)} @ {entry["offset"]:#x}</span></p>'
            f'<div class="zx-cells">{cells}</div></div>')


def instructions(reference: Image, library: Image) -> str:
    return ('<figure class="zx-figure zx-records-figure">'
            + instruction(reference, 'return') + instruction(library, 'add') + '</figure>')


def pipeline(reference: Image) -> str:
    steps = [
        ('Sources', 'C99 · TS · JS · Lua · Python · Java'),
        ('Languages', 'one typed graph, optimized once'),
        ('.zx image', f'{reference.info["format"]} · revision {reference.info["version"]}'),
        ('Verifier', 'whole image checked before any code runs'),
        ('Execute', 'interpreter or LLVM native code'),
        ('Hosts', 'Linux · Android · Web'),
    ]
    items = ''.join(f'<li><b>{escape(title)}</b><span>{escape(detail)}</span></li>'
                    for title, detail in steps)
    return f'<figure class="zx-figure"><ol class="zx-flow">{items}</ol></figure>'


def build(spec: str) -> dict[str, str]:
    match = re.search(r'^## Reference vector\n.*?^```hex\n(.*?)^```', spec, re.MULTILINE | re.DOTALL)
    if not match:
        raise SystemExit('The specification has no reference vector')
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / 'library.zx').write_bytes(bytes.fromhex(''.join(match.group(1).split())))
        (work / 'add.ts').write_text(LIBRARY, encoding='utf-8')
        run('encode', work / 'add.ts', '-o', work / 'add.zx')
        reference, library = (Image(name, (work / name).read_bytes(), inspect(work / name))
                              for name in ('library.zx', 'add.zx'))
    return {
        'pipeline': pipeline(reference),
        'layout': word_map(reference),
        'records': records(reference, library),
        'instructions': instructions(reference, library),
    }


def expand(body: str, spec: str) -> str:
    """Replace each `<!-- zx-figure: name -->` marker with its drawn figure."""
    names = MARKER.findall(body)
    if not names:
        return body
    figures = build(spec)
    unknown = sorted(set(names) - figures.keys())
    if unknown:
        raise SystemExit(f'Unknown ZX figures: {", ".join(unknown)}')
    return MARKER.sub(lambda match: figures[match.group(1)], body)
