#!/usr/bin/env python3
"""Generate the canonical ZX01 specification page from real compiler output.

site/zx.html is written by this script and never hand-edited. Every byte,
offset, count and decoded value comes from examples/hello.tsx, compiled by
this checkout's compiler and cross-checked word by word against
`ziran inspect --graph`. The instruction table is parsed from
src/zx/instructions.def, and the 132-byte reference vector is taken from
plans/zx/image.md and validated by the reader, including its reject case.

    python3 scripts/site_zx.py
"""

import re
import subprocess
import tempfile
from html import escape
from pathlib import Path

from site_zx_figures import ROOT, Image, compiler, inspect, plural, run

OUT = ROOT / 'site'
ASSETS = OUT / 'assets'
EXAMPLE = ROOT / 'examples/hello.tsx'
IMPORT_EXAMPLE = ROOT / 'examples/module-libraries/embedded-guest.tsx'
SPEC = ROOT / 'plans/zx/image.md'
DEFS = ROOT / 'src/zx/instructions.def'
TITLE = 'ZX01 specification'

TABLES = ['Header', 'Text', 'Bytes', 'Signatures', 'Descriptors', 'Imports',
          'Modules', 'Functions', 'Resources', 'Entry', 'Locations']
# Field that starts a new record inside each table.
RECORD_FIELD = {
    'Text': 'units', 'Bytes': 'length', 'Signatures': 'parameters', 'Descriptors': 'count',
    'Imports': 'interface', 'Modules': 'identity', 'Functions': 'owner', 'Resources': 'mime',
    'Locations': 'function',
}


def reference_vector() -> bytes:
    """The 132-byte library from the specification's own reference vector."""
    spec = SPEC.read_text(encoding='utf-8')
    match = re.search(r'^## Reference vector\n.*?^```hex\n(.*?)^```', spec, re.MULTILINE | re.DOTALL)
    if not match:
        raise SystemExit('The specification has no reference vector')
    return bytes.fromhex(''.join(match.group(1).split()))


def instruction_rows() -> list[dict]:
    """Name, opcode, operand count and operand kinds from instructions.def."""
    source = DEFS.read_text(encoding='utf-8')
    rows = []
    at = 0
    while (start := source.find('ZX_INSTRUCTION(', at)) >= 0:
        depth, end = 1, start + len('ZX_INSTRUCTION(')
        while depth:
            if source[end] == '(':
                depth += 1
            elif source[end] == ')':
                depth -= 1
            end += 1
        at = end
        header = source[start + 15:end - 1].split(',', 3)
        if len(header) != 4 or not header[1].strip().isdigit() or not header[2].strip().lstrip('-').isdigit():
            continue  # the macro's own documentation, not a definition
        name, number, count, body = header
        rows.append(instruction_row(name.strip(), int(number.strip()), int(count.strip()), body))
    if not rows:
        raise SystemExit('Unrecognized ZX instruction definition')
    # Conditional implementations (AWAIT) repeat a name under #ifdef with the
    # same wire signature; keep the first.
    unique = {}
    for row in rows:
        first = unique.setdefault(row['name'], row)
        if (first['id'], first['count']) != (row['id'], row['count']):
            raise SystemExit(f'Conflicting wire signature for {row["name"]}')
    rows = list(unique.values())
    if len({row['id'] for row in rows}) != len(rows):
        raise SystemExit('Conflicting ZX instruction numbers')
    return rows


def instruction_row(name: str, number: int, count: int, body: str) -> dict:
    """Classify each operand slot: register write, value, text index or immediate."""
    kinds: dict[int, str] = {}
    tails = re.findall(r'ZX_VALUES\(\w+, ([RS]), (\d+), (\d+)\)', body)
    body = re.sub(r'ZX_VALUES\(\w+, [RS], \d+, \d+\);?', '', body)
    for slot in re.findall(r'R\(a\[(\d+)\]\)\s*=(?!=)', body):
        kinds[int(slot)] = 'out'
    for pattern, kind in ((r'S\(a\[(\d+)\]\)', 'text'), (r'R\(a\[(\d+)\]\)', 'val')):
        for slot in re.findall(pattern, body):
            kinds.setdefault(int(slot), kind)
    for slot in re.findall(r'(?<![RS(])a\[(\d+)\]', body):
        kinds.setdefault(int(slot), 'imm')
    operands = [kinds.get(slot, 'imm') for slot in range(max(abs(count), max(kinds, default=0) + 1))]
    tail = ''
    if count < 0:
        names = {'R': 'val', 'S': 'text'}
        if len(tails) == 2:
            tail = f'then {names[tails[0][0]]}·{names[tails[1][0]]} pairs from a{tails[0][1]}'
        elif tails:
            tail = f'then {names[tails[0][0]]} from a{tails[0][1]}'
    return {'name': name, 'id': number, 'count': count, 'operands': operands, 'tail': tail}


class Page(Image):
    """Decoded image plus record spans for the interactive byte view."""

    def __init__(self, name: str, data: bytes, info: dict):
        self.function_table = {item['offset']: item for item in info['functionTable']}
        super().__init__(name, data, info)
        self.records = self.collect_records()
        self.labels = {rid: self.label(rid) for rid in sorted({r['rid'] for r in self.records.values()})}

    def collect_records(self) -> dict[int, dict]:
        """Map each word offset to the record it belongs to."""
        spans: list[tuple[int, int, str, str]] = []
        for table, field in RECORD_FIELD.items():
            starts = [word['offset'] for word in self.words
                      if word['table'] == table and word['field'] == field]
            finish = self.end(table)
            for index, start in enumerate(starts):
                stop = starts[index + 1] if index + 1 < len(starts) else finish
                spans.append((start, stop, f'{table.lower()}-{index}', table))
        starts = [word['offset'] for word in self.words
                  if word['table'] == 'Modules' and word['field'] == 'name']
        for index, start in enumerate(starts):
            spans.append((start, start + 12, f'exports-{index}', 'Exports'))
        entry = next((start, stop) for name, start, stop in self.tables if name == 'Entry')
        spans.append((entry[0], entry[1], 'entry', 'Entry'))
        spans.append((0, 16, 'header', 'Header'))
        # Every count word belongs to its table, not to a record.
        for name, start, _ in self.tables:
            if name not in ('Header', 'Entry'):
                spans.append((start, start + 4, f'{name.lower()}-count', name))
        records: dict[int, dict] = {}
        for start, end, rid, table in spans:
            for offset in range(start, end, 4):
                records[offset] = {'rid': rid, 'table': table, 'end': end}
        return records

    def label(self, rid: str) -> str:
        """A short human label for one record, from the decoded values."""
        words = [word for word in self.words if self.records[word['offset']]['rid'] == rid]
        if rid in ('header', 'entry') or rid.endswith('-count'):
            return ' · '.join(word['value'] for word in words)
        table, index = rid.rsplit('-', 1)
        index = int(index)
        words = [word for word in self.words if self.records[word['offset']]['rid'] == rid]
        if table == 'text':
            return self.graph['text'][index]
        if table == 'functions':
            info = self.function_table[words[0]['offset']]
            return f'{self.graph["functions"][index]["name"]} · {plural(info["instructions"], "instruction")}'
        if table == 'exports':
            name = self.graph['modules'][0]['exports'][index]['name']
            return f'{name} → {words[1]["value"]}'
        if table == 'resources':
            mime = self.graph['resources'][index]['mime']
            return f'{self.graph["text"][mime] if isinstance(mime, int) else mime}'
        if table == 'signatures':
            return self.signature(index)
        if table == 'modules':
            return self.graph['modules'][index]['identity']
        if table == 'bytes':
            return words[0]['value']
        return ' · '.join(f'{word["field"]}: {word["value"]}' for word in words)


def hexword(data: bytes, offset: int) -> str:
    return data[offset:offset + 4].hex()


def word_button(image: Page, word: dict) -> str:
    record = image.records[word['offset']]
    detail = f'{word["field"]}: {word["value"]}'
    label = f'{word["offset"]:#05x} {word["table"]} {detail}'
    return (f'<button type="button" class="zx01-w t-{word["table"].lower()}" '
            f'data-o="{word["offset"]}" data-t="{word["table"]}" data-r="{record["rid"]}" '
            f'data-v="{escape(detail)}" aria-label="{escape(label)}">'
            f'{hexword(image.data, word["offset"])}</button>')


def byte_view(image: Page) -> str:
    rows = []
    for start in range(0, len(image.data), 16):
        cells = ''.join(word_button(image, word) for word in image.words
                        if start <= word['offset'] < start + 16)
        rows.append(f'<div class="zx01-row"><span class="zx01-off">{start:#06x}</span>{cells}</div>')
    return (f'<div class="zx01-hex" id="zx01-hex" role="group" '
            f'aria-label="Every word of {escape(image.name)}">{"".join(rows)}</div>')


def record_chips(image: Page) -> str:
    seen = sorted({record['rid'] for record in image.records.values()},
                  key=lambda rid: min(offset for offset, record in image.records.items()
                                      if record['rid'] == rid))
    groups = []
    counts: dict[str, int] = {}
    for rid in seen:
        table = image.records[next(offset for offset, record in image.records.items()
                                   if record['rid'] == rid)]['table']
        counts[table] = counts.get(table, 0) + 1
    order = [name for name in TABLES if name in counts] + (
        ['Exports'] if 'Exports' in counts else [])
    for table in order:
        rids = [rid for rid in seen
                if image.records[next(offset for offset, record in image.records.items()
                                      if record['rid'] == rid)]['table'] == table]
        chips = ''.join(
            f'<button type="button" class="zx01-chip t-{table.lower()}" data-r="{rid}">'
            f'{escape(short(image.labels[rid]))}</button>'
            for rid in rids)
        groups.append(f'<div class="zx01-group"><p class="zx01-label">{table}</p>'
                      f'{chips}</div>')
    return f'<div class="zx01-record-groups">{"".join(groups)}</div>'


def short(text: str, limit: int = 26) -> str:
    return text if len(text) <= limit else text[:limit - 1] + '…'


def record_start(image: Page, rid: str) -> int:
    return min(offset for offset, record in image.records.items() if record['rid'] == rid)


def svg(width: int, height: int, body: str, title: str) -> str:
    return (f'<svg class="zx01-svg" viewBox="0 0 {width} {height}" role="group" '
            f'aria-label="{escape(title)}">{body}</svg>')


def record_count(image: Page, name: str) -> int:
    """Distinct records in a table, excluding the count word itself."""
    prefix = f'{name.lower()}-'
    return sum(1 for record in {r['rid'] for r in image.records.values()}
               if record.startswith(prefix) and not record.endswith('-count'))


def layout_svg(image: Page) -> str:
    """Diagram 1: the header and the eleven tables, sized by hello.zx's real bytes."""
    total = len(image.data) - 16
    top = 30
    header = ('<g class="zx01-seg t-header" data-t="Header" tabindex="0" role="button" '
              'aria-label="Header, bytes 0 to 15">'
              '<rect x="0" y="2" width="360" height="24" rx="4" />'
              '<text x="8" y="18" class="zx01-name">Header</text>'
              f'<text x="352" y="18" class="zx01-value" text-anchor="end">'
              f'magic {image.info["format"]} · revision {image.info["version"]}</text></g>')
    bars = [header]
    for name, start, stop in list(image.tables)[1:]:
        size = stop - start
        height = max(20, round(size / total * 170))
        records = record_count(image, name)
        label = plural(records, 'record') if records else 'empty'
        bars.append(
            f'<g class="zx01-seg t-{name.lower()}" data-t="{name}" tabindex="0" role="button" '
            f'aria-label="{name} table, bytes {start} to {stop - 1}, {label}">'
            f'<rect x="0" y="{top}" width="360" height="{height}" rx="4" />'
            f'<text x="8" y="{top + height / 2 + 4}" class="zx01-name">{name}</text>'
            f'<text x="352" y="{top + height / 2 + 4}" class="zx01-value" text-anchor="end">'
            f'{start:#06x}–{stop - 1:#06x} · {label}</text></g>')
        top += height + 4
    return svg(360, top, ''.join(bars),
               'File layout of hello.zx: the 16-byte header, then Text, Bytes, '
               'Signatures, Descriptors, Imports, Modules, Functions, Resources, '
               'Entry and Locations')


def references_svg(image: Page, import_example: Page) -> str:
    """Diagram 2: which table references which."""
    left, right = 10, 232
    nodes = {
        'Entry': (left, 16), 'Modules': (left, 78), 'Functions': (left, 140),
        'Locations': (left, 202), 'Imports': (left, 264), 'Resources': (left, 326),
        'Text': (right, 47), 'Signatures': (right, 109), 'FunctionsR': (right, 171),
        'Bytes': (right, 233), 'Core': (right, 295),
    }
    edges = [
        ('Entry', 'Modules', 'root'),
        ('Modules', 'Text', 'identity'),
        ('Modules', 'FunctionsR', 'initializer'),
        ('Functions', 'Text', 'name'),
        ('Functions', 'Signatures', 'signature'),
        ('Locations', 'FunctionsR', 'function'),
        ('Imports', 'Text', 'interface'),
        ('Imports', 'Signatures', 'signature'),
        ('Imports', 'Core', 'operation + ABI'),
        ('Resources', 'Text', 'mime'),
        ('Resources', 'Bytes', 'payload'),
    ]
    shapes = []
    for name, (x, y) in nodes.items():
        label = {'Core': 'Core modules', 'FunctionsR': 'Functions'}.get(name, name)
        key = 'functions' if name == 'FunctionsR' else ('core' if name == 'Core' else name.lower())
        note = node_note(image, key)
        dashed = ' zx01-dashed' if name == 'Core' else ''
        shapes.append(
            f'<g class="zx01-node{dashed}" data-t="{node_table(name)}" tabindex="0" role="button" '
            f'aria-label="{escape(label + ": " + note)}">'
            f'<rect x="{x}" y="{y}" width="135" height="46" rx="6" />'
            f'<text x="{x + 8}" y="{y + 19}" class="zx01-name">{label}</text>'
            f'<text x="{x + 8}" y="{y + 36}" class="zx01-sub">{escape(note)}</text></g>')
    arrows, labels = [], []
    groups: dict[str, list[tuple]] = {}
    for edge in edges:
        groups.setdefault(edge[0], []).append(edge)
    for source, group in groups.items():
        slots = len(group)
        for index, edge in enumerate(group):
            label = edge[2]
            (x1, y1), (x2, y2) = nodes[source], nodes[edge[1]]
            start = (x1 + 135, y1 + 23)
            stop = (x2, y2 + 23)
            bend = (start[0] + stop[0]) / 2
            arrows.append(
                f'<path class="zx01-edge" d="M {start[0]} {start[1]} C {bend} {start[1]}, '
                f'{bend} {stop[1]}, {stop[0]} {stop[1]}" />')
            # Each group of outgoing labels stacks in fixed slots; same-column
            # edges get theirs beside the nodes, others centered in the gap.
            if x2 == x1:
                pos = (start[0] + 8, (start[1] + stop[1]) / 2 - 4)
                anchor = 'start'
            else:
                pos = ((start[0] + stop[0]) / 2, start[1] - 8 + index * 13.5 - (slots - 1) * 6.75)
                anchor = 'middle'
            labels.append(
                f'<text x="{pos[0]:.0f}" y="{pos[1]:.0f}" '
                f'class="zx01-edge-label" text-anchor="{anchor}">{escape(label)}</text>')
    entry = import_example.graph['imports'][0]
    caption = (f'<p class="zx01-caption">Imports bind core module exports by interface, '
               f'operation, ABI version and signature — e.g. '
               f'<code>{escape(entry["interface"])}</code> · '
               f'<code>{escape(entry["operation"])}</code> · ABI '
               f'{escape(entry["abiVersion"])} from '
               f'<code>{IMPORT_EXAMPLE.relative_to(ROOT)}</code>.</p>')
    return svg(380, 360, ''.join(arrows) + ''.join(shapes) + ''.join(labels),
               'How the ZX01 tables reference each other') + caption


def node_table(name: str) -> str:
    return {'FunctionsR': 'Functions', 'Core': 'Modules'}.get(name, name)


def node_note(image: Page, table: str) -> str:
    if table == 'core':
        return 'one C99 module each'
    nouns = {'text': 'string', 'bytes': 'blob', 'signatures': 'signature',
             'imports': 'import', 'modules': 'module', 'functions': 'function',
             'resources': 'resource', 'entry': 'entry', 'locations': 'location'}
    irregular = {'entry': 'entries'}
    if table == 'exports':
        return plural(len(image.graph['modules'][0]['exports']), 'export')
    noun = nouns.get(table, table)
    return plural(record_count(image, table.capitalize()), noun, irregular.get(noun))


def machine_svg(image: Page) -> str:
    """Diagram 3: typed registers, per-runtime linear memory, C99 core modules."""
    registers = image.info['functionTable'][0]['registers']
    types = ''.join(
        f'<g><rect x="{12 + index * 68}" y="44" width="60" height="24" rx="12" '
        f'class="zx01-chipbox" /><text x="{42 + index * 68}" y="60" '
        f'class="zx01-chip-text" text-anchor="middle">{kind}</text></g>'
        for index, kind in enumerate(['i32', 'i64', 'f32', 'f64', 'dyn']))
    memory = ''.join(
        f'<rect x="{12 + index * 14}" y="150" width="12" height="18" rx="2" '
        f'class="{"zx01-reserved" if index < 16 else "zx01-cell"}" />'
        for index in range(24))
    body = f'''
<g class="zx01-layer"><rect x="0" y="12" width="360" height="86" rx="8" />
  <text x="12" y="32" class="zx01-name">Typed registers</text>{types}
  <text x="12" y="88" class="zx01-sub">hello &lt;init&gt; uses {registers} registers</text></g>
<g class="zx01-layer"><rect x="0" y="112" width="360" height="76" rx="8" />
  <text x="12" y="132" class="zx01-name">Linear memory · one per runtime</text>{memory}
  <text x="348" y="164" class="zx01-sub" text-anchor="end">little-endian · bytes 0–15 reserved</text></g>
<g class="zx01-layer"><rect x="0" y="202" width="360" height="56" rx="8" />
  <text x="12" y="222" class="zx01-name">C99 core modules</text>
  <text x="12" y="240" class="zx01-sub">shared C99 exports, called through declared imports</text></g>
<g class="zx01-layer zx01-outside"><rect x="0" y="272" width="360" height="38" rx="8" />
  <text x="12" y="292" class="zx01-name">Host providers</text>
  <text x="348" y="292" class="zx01-sub" text-anchor="end">device I/O · outside the image</text></g>
<path class="zx01-edge" d="M 180 98 L 180 112" />
<path class="zx01-edge" d="M 180 188 L 180 202" />
<path class="zx01-edge zx01-dashed" d="M 180 258 L 180 272" />'''
    return svg(360, 310, body,
               'Execution model: typed i32, i64, f32, f64 and dynamic registers, one '
               'linear memory per runtime, calls into shared C99 core modules')


def targets_figure(image: Page) -> str:
    """One image, every target: cards for each platform the tree ships today."""
    targets = [
        ('Linux', [
            ('Runs', 'in the ziran runner — or ahead-of-time compiled to machine code'),
            ('Draws', 'with OpenGL ES 3 in a desktop window'),
            ('Ships', 'as a .zx file; <code>ziran install</code> turns it into an installed app'),
        ]),
        ('Windows', [
            ('Runs', 'in the same runner, cross-built as a Windows .exe (command line today)'),
            ('Draws', 'no windows yet — desktop drawing targets are Linux, web and Android'),
            ('Ships', 'as a .zx file run from the console'),
        ]),
        ('Web', [
            ('Runs', 'in your browser — the same executor compiled to WebAssembly'),
            ('Draws', 'with WebGL 2'),
            ('Ships', 'as static files on a web page (<code>--target web</code>)'),
        ]),
        ('Android', [
            ('Runs', 'in the Ziran Android app — the same executor inside'),
            ('Draws', 'with OpenGL ES 3'),
            ('Ships', 'packaged inside the app'),
        ]),
    ]
    cards = ''.join(
        f'<div class="zx01-target"><h3>{name}</h3>'
        + ''.join(f'<p><b>{verb}</b> {body}</p>' for verb, body in rows)
        + '</div>'
        for name, rows in targets)
    digest = image.info['sha256'][:12]
    return f'''<figure class="zx01-targets">
<div class="zx01-image-chip"><b>{escape(image.name)}</b>
<span>{image.info["format"]} revision {image.info["version"]} · {len(image.data)} bytes · sha256 {digest}…</span></div>
<div class="zx01-target-grid">{cards}</div>
<figcaption>Every host verifies the whole image once — at install or first launch;
a later launch whose recorded digest matches runs without re-checking.</figcaption>
</figure>'''


def encoding_figure(image: Page) -> str:
    """The packed instruction header word, drawn from a real instruction."""
    step = next(item for item in image.instructions if item['op'] == 'text.const')
    data = step['bytes']
    return f'''<figure class="zx01-word-figure">
<div><span>bits 31–16</span><b>{plural(step['count'], 'operand')}</b><code>{data[2:4].hex()}</code></div>
<div><span>bits 15–8</span><b>result type</b><code>{data[1:2].hex()}</code></div>
<div><span>bits 7–0</span><b>opcode</b><code>{data[0:1].hex()}</code></div>
<figcaption>The <code>{step['op']}</code> header at {step['offset']:#x} reads text pool
entry {step['values'][0]} into a dynamic register.</figcaption></figure>'''


HEADER = '''<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
  <meta name="description" content="The ZX01 portable image: file layout, table references, execution model, instruction set and targets, generated from the compiler's own output.">
  <title>{title} · Ziran</title><link rel="canonical" href="https://ziran-lang.org/zx">
  <link rel="icon" href="assets/logo-capybara.png" type="image/png">
  <script src="assets/header.js"></script><link rel="stylesheet" href="assets/header.css">
  <link rel="stylesheet" href="styles.css"><link rel="stylesheet" href="assets/zx01.css"><link rel="stylesheet" href="assets/syntax.css">
  <script defer data-manual src="assets/syntax.js"></script><script defer src="assets/zx01.js"></script>
</head>
<body><a class="skip-link" href="#main">Skip to content</a>{header}
<svg width="0" height="0" style="position:absolute" aria-hidden="true"><defs><marker
  id="zx01-arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7"
  orient="auto-start-reverse"><path class="zx01-arrow-head" d="M 0 0 L 10 5 L 0 10 z"
  /></marker></defs></svg>
<main id="main" class="zx01">
  <div class="zx01-intro">
    <h1>{title}</h1>
    <p>ZX01 is the portable image of the Ziran compiler. One <code>.zx</code> file carries
    a linked program, its typed operations and its resources, and every host checks the
    same bytes once, when the image is installed or first launched — a later launch whose
    recorded digest matches maps the image and decodes each function on its first call.
    C99, TypeScript, JavaScript, Lua, Python and Java compile to this one image. All words
    are unsigned little-endian 32-bit integers.</p>
    <p class="zx01-actions"><a class="zx01-pdf" href="zx01-specification.pdf">Download
    PDF</a><span class="zx01-pdf-hint">same content, printable A4</span></p>
    <p class="zx01-facts">{facts}</p>
  </div>
'''

FOOTER = '''</main>
  <footer><nav aria-label="Related pages">
    <a href="docs.html">Documentation</a><a href="get-started.html">Get started</a>
    <a href="#main">Back to top ↑</a>
  </nav></footer>
</body>
</html>
'''


def section(anchor: str, title: str, text: str, body: list[str]) -> list[str]:
    return ([f'<section aria-labelledby="{anchor}"><h2 id="{anchor}">{title}</h2>'
             f'<p>{text}</p>', *body, '</section>'])


def fact_chips(image: Page) -> str:
    chips = [
        ('magic', '5a 58 30 31'),
        # Revision 2 carries the typed-exports descriptors; revision 1 had none.
        ('revision', f"{image.info['version']} · typed exports (rev 1: none)"),
        ('example', f'{image.name} · {len(image.data)} bytes'),
        ('sha256', image.info['sha256'][:12] + '…'),
    ]
    return ' '.join(f'<span class="zx01-fact"><b>{name}</b> {escape(value)}</span>'
                    for name, value in chips)


def instructions_table(rows: list[dict], print: bool = False) -> str:
    body = []
    for row in sorted(rows, key=lambda item: item['id']):
        slots = []
        for index, kind in enumerate(row['operands']):
            slots.append({'out': f'→ a{index}', 'val': f'val a{index}',
                          'text': f'text a{index}', 'imm': f'imm a{index}'}[kind])
        signature = ' · '.join(slots) + (' · ' + row['tail'] if row['tail'] else '')
        count = f'≥ {abs(row["count"])}' if row['count'] < 0 else str(row['count'])
        body.append(f'<tr data-k="{row["name"].lower()} {row["id"]}">'
                    f'<th scope="row"><code>{row["name"]}</code></th>'
                    f'<td>{row["id"]}</td><td>{count}</td>'
                    f'<td><code>{escape(signature)}</code></td></tr>')
    controls = ('' if print else
                '<input id="zx01-ops-q" type="search" '
                'placeholder="Filter by name or opcode…" aria-label="Filter instructions" />'
                '<p class="zx01-ops-count" aria-live="polite"></p>')
    return (f'<div class="zx01-ops-wrap">{controls}'
            '<table class="zx01-ops"><thead><tr><th scope="col">Instruction</th>'
            '<th scope="col">ID</th><th scope="col">Operands</th>'
            '<th scope="col">Operand kinds</th></tr></thead>'
            f'<tbody>{"".join(body)}</tbody></table></div>')


def details(summary: str, body: str) -> str:
    return f'<details><summary>{summary}</summary>{body}</details>'


def vector_figure(vector: bytes) -> str:
    rows = [f'<span class="zx01-vector-row"><i>{at:#04x}</i> {vector[at:at + 16].hex(" ")}</span>'
            for at in range(0, len(vector), 16)]
    return (f'<div class="zx01-vector">{"".join(rows)}</div>'
            '<p>At byte 108, change <code>52 00 00 00</code> to <code>52 00 ff ff</code>: '
            'the zero resource count then reads as a noncanonical extended operand count, '
            'which every reader must reject.</p>')


def build_sections(hello: Page, guest: Page, vector: bytes, rows: list[dict],
                   print: bool) -> list[str]:
    hint = ['<p class="zx01-detail" aria-live="polite" id="zx01-detail">Select a '
            'word, diagram segment or record.</p>'] if not print else []
    wrap = (lambda summary, body: details(summary, body)) if not print else \
           (lambda summary, body: f'<div class="zx01-open"><h3>{summary}</h3>{body}</div>')
    return [
        *section('layout', 'File layout',
                 f'Eleven parts follow one another: the 16-byte header, then ten tables, '
                 f'each a count word then records. The diagrams and byte view show '
                 f'<code>{EXAMPLE.relative_to(ROOT)}</code> compiled by this checkout.'
                 + ('' if print else ' Select any word, segment or record to see its partner.'),
                 [layout_svg(hello), byte_view(hello), *hint, record_chips(hello)]),
        *section('references', 'Table references',
                 'Indices are zero-based and point into other tables; '
                 '<code>0xffffffff</code> marks an absent optional field.',
                 [references_svg(hello, guest)]),
        *section('machine', 'Execution model',
                 'Instructions run on typed registers; each runtime owns one linear '
                 'memory; shared behaviour lives in C99 core modules.',
                 [machine_svg(hello)]),
        *section('instructions', 'Instructions',
                 f'One shared instruction set serves the interpreter, the LLVM backend '
                 f'and the image, generated from <code>{DEFS.relative_to(ROOT)}</code>.',
                 [encoding_figure(hello),
                  wrap('The full instruction table', instructions_table(rows, print))]),
        *section('targets', 'One image, every target',
                 'The same verified bytes start on every target; only the execution '
                 'path and providers differ.',
                 [targets_figure(hello)]),
        *section('verify', 'Verification',
                 'A host verifies the whole image once — when the image is installed or '
                 'first launched; a later launch whose recorded digest matches runs '
                 'without re-checking.',
                 [wrap('Verification steps, error categories and the reference vector',
                       '<ol><li>Check framing, revision, features, padding and exact '
                       'end of input with bounded counts.</li>'
                       '<li>Resolve tables, ownership, initializers, entries, '
                       'signatures and imports; reject dangling indices and missing '
                       'providers.</li>'
                       '<li>Check terminators, reachability, dominance, inputs, edges, '
                       'results, captures and immediate ranges; derive effects.</li>'
                       '<li>Report a category (format, version, limit, link, type, '
                       'control, capability, execution), the byte offset and any '
                       'source location.</li></ol>' + vector_figure(vector))]),
        *section('build', 'Build and inspect',
                 'The commands below rebuild the exact image shown on this page.',
                 [wrap('Build, inspect and run hello',
                       '<pre tabindex="0" aria-label="Build, inspect and run the hello '
                       'example"><code class="language-sh">./ziran build '
                       'examples/hello.tsx -o build/hello.zx\n'
                       './ziran inspect build/hello.zx --details\n'
                       './ziran inspect build/hello.zx --graph\n'
                       './ziran run build/hello.zx</code></pre>'
                       '<p>The image opens a window titled “hello” with one heading; '
                       f'its sha256 is <code>{hello.info["sha256"]}</code>.</p>')]),
    ]


PRINT_HEADER = '''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>ZX01 specification</title>
<link rel="stylesheet" href="assets/zx01.css">
<link rel="stylesheet" href="assets/syntax.css">
<style>
/* The site palette, pinned to its light values: zx01.css and the diagrams
 * read these variables, and the PDF must not follow a dark scheme. */
:root {
  --site-bg: #f8faf7; --site-surface: #fff; --site-soft: #eaf1eb;
  --site-ink: #182f29; --site-muted: #50655e; --site-line: #d8e3dc;
  --site-accent: #12684f;
  --bg: var(--site-bg); --surface: var(--site-surface); --surface-muted: var(--site-soft);
  --ink: var(--site-ink); --muted: var(--site-muted); --line: var(--site-line);
  --accent: var(--site-accent); --code: var(--site-soft); --card: var(--site-surface);
  --accent-ink: #fff; --rust: #a64e32;
}
body { margin: 0; font: 10.5pt/1.55 Georgia, "Times New Roman", serif; color: var(--ink); background: #fff; }
h1, h2, h3 { font-family: "Helvetica Neue", Helvetica, Arial, sans-serif; color: #101815; }
h1 { font-size: 26pt; margin: 0 0 10pt; }
h2 { font-size: 15pt; margin: 22pt 0 8pt; page-break-after: avoid; }
h3 { font-size: 12pt; margin: 16pt 0 6pt; page-break-after: avoid; }
p { margin: 6pt 0; }
a { color: inherit; text-decoration: none; }
code, pre { font: 8.5pt/1.45 "SFMono-Regular", Menlo, Consolas, monospace; }
pre { white-space: pre-wrap; word-break: break-all; }
.zx01-title-page { page-break-after: always; padding-top: 60mm; }
.zx01-eyebrow { font: 10pt "Helvetica Neue", Helvetica, Arial, sans-serif;
  letter-spacing: 0.18em; text-transform: uppercase; color: #46584e; }
.zx01-title-facts { margin-top: 18mm; }
.zx01-title-facts dt { font: bold 9pt "Helvetica Neue", Helvetica, Arial, sans-serif;
  text-transform: uppercase; letter-spacing: 0.08em; color: #46584e; margin-top: 5mm; }
.zx01-title-facts dd { margin: 1mm 0 0; font-size: 10.5pt; }
section { page-break-inside: auto; }
.zx01-ops-wrap { margin-top: 6pt; }
table { border-collapse: collapse; width: 100%; font-size: 8.5pt; }
th, td { border-bottom: 0.5pt solid #ccd6d0; padding: 3pt 5pt; text-align: left;
  vertical-align: top; }
thead th { border-bottom: 1pt solid #17211c; font-size: 8pt;
  font-family: "Helvetica Neue", Helvetica, Arial, sans-serif; text-transform: uppercase;
  letter-spacing: 0.05em; }
tr { page-break-inside: avoid; }
svg { max-width: 100%; height: auto; }
.zx01-vector, .zx01-hex { white-space: pre-wrap; }
.zx01-open > h3 { margin-top: 14pt; }
.zx01-fact, .zx01-chip { border: 0.5pt solid #ccd6d0; border-radius: 3pt;
  padding: 1pt 4pt; font: 8pt "Helvetica Neue", Helvetica, Arial, sans-serif; }
</style>
</head>
<body>
'''


def render_pdf(source: Path, destination: Path) -> bytes:
    script = ROOT / 'scripts/zx_pdf.mjs'
    completed = subprocess.run(['node', str(script), str(source), str(destination)],
                               cwd=ROOT, capture_output=True, text=True)
    if completed.returncode != 0 or not destination.exists():
        raise SystemExit(f'PDF render failed: {completed.stderr.strip() or completed.stdout.strip()}')
    return destination.read_bytes()


def page_count(pdf: bytes) -> int:
    return len(re.findall(rb'/Type\s*/Page(?!s)', pdf))


def build_pages(hello: Page, guest: Page, vector: bytes, rows: list[dict]) -> None:
    from site_header import site_header as render
    sections = build_sections(hello, guest, vector, rows, print=False)
    page = (HEADER.format(title=TITLE, header=render('zx'), facts=fact_chips(hello))
            + f'<div class="zx01-body">{"".join(sections)}</div>' + FOOTER)
    (OUT / 'zx.html').write_text(page, encoding='utf-8')
    print(f'{(OUT / "zx.html").relative_to(ROOT)} ({len(page)} bytes, '
          f'{len(hello.words)} words, {len(rows)} instructions)')

    title = f'''<article class="zx01-title-page">
  <p class="zx01-eyebrow">Ziran · portable image format</p>
  <h1>{TITLE}</h1>
  <p>C99, TypeScript, JavaScript, Lua, Python and Java compile to one portable image.
  This document is generated from the compiler’s own output — the same bytes, tables
  and diagrams as the specification page.</p>
  <dl class="zx01-title-facts">
    <dt>Revision</dt><dd>ZX01 revision {hello.info['version']}</dd>
    <dt>Reference example</dt><dd>{hello.name} · {len(hello.data)} bytes</dd>
    <dt>SHA-256</dt><dd>{hello.info['sha256']}</dd>
    <dt>Instructions</dt><dd>{len(rows)}</dd>
    <dt>Generator</dt><dd>scripts/site_zx.py</dd>
  </dl>
</article>
'''
    print_doc = PRINT_HEADER + title + f'{"".join(build_sections(hello, guest, vector, rows, print=True))}</body></html>'
    print_html = OUT / 'zx01-print.html'
    print_html.write_text(print_doc, encoding='utf-8')
    pdf_path = OUT / 'zx01-specification.pdf'
    try:
        pdf = render_pdf(print_html, pdf_path)
    finally:
        print_html.unlink(missing_ok=True)
    print(f'{pdf_path.relative_to(ROOT)} ({len(pdf)} bytes, {page_count(pdf)} pages)')


def main() -> None:
    compiler()
    rows = instruction_rows()
    vector = reference_vector()
    with tempfile.TemporaryDirectory(dir=ROOT / 'build') as directory:
        work = Path(directory)
        (work / 'library.zx').write_bytes(vector)
        mutated = bytearray(vector)
        mutated[108:112] = b'\x52\x00\xff\xff'
        (work / 'mutated.zx').write_bytes(bytes(mutated))
        run('encode', EXAMPLE, '-o', work / 'hello.zx')
        run('encode', IMPORT_EXAMPLE, '-o', work / 'guest.zx')
        images = {}
        for name in ('library.zx', 'hello.zx', 'guest.zx'):
            path = work / name
            images[name] = (path.read_bytes(), inspect(path))
        if not images['guest.zx'][1]['graph']['imports']:
            raise SystemExit(f'{IMPORT_EXAMPLE} produced no imports to cite')
        rejection = subprocess.run([compiler(), 'inspect', work / 'mutated.zx', '--graph'],
                                   capture_output=True, text=True)
        if rejection.returncode == 0:
            raise SystemExit('The reference-vector reject case was accepted')
    hello = Page('hello.zx', *images['hello.zx'])
    guest = Page('guest.zx', *images['guest.zx'])
    ASSETS.mkdir(parents=True, exist_ok=True)
    (ASSETS / 'hello.zx').write_bytes(images['hello.zx'][0])
    build_pages(hello, guest, vector, rows)
    print(f'assets/hello.zx ({len(images["hello.zx"][0])} bytes)')


if __name__ == '__main__':
    main()
