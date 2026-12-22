"""Optional SDK appendix. All diagrams use decoded output from this SDK."""
import re
import json
import hashlib
import subprocess
import tempfile
from html import escape
from pathlib import Path

from site_zx_figures import ROOT, Image, compiler, inspect, plural, run

EXAMPLE = ROOT / 'examples/hello-window/main.tsx'
IMPORT_EXAMPLE = ROOT / 'examples/module-libraries/embedded-guest.tsx'
PUBLIC_SPEC = ROOT / 'spec/zx-spec'
SDK_REPO = 'https://git.waozi.xyz/ziran/ziran'
# Each explored example is one SDK example folder: (key, language, entry).
EXPLORE = {
    'hello-world': ('Hello World · console',
                    'Prints “Hello World” to the console without opening a window.',
                    [('typescript', 'TypeScript', 'main.ts'), ('tsx', 'TSX', 'main.tsx'),
                     ('javascript', 'JavaScript', 'main.js'),
                     ('lua', 'Lua', 'main.lua'), ('python', 'Python', 'main.py'),
                     ('java', 'Java', 'main.java'), ('c', 'C', 'main.c')]),
    'hello-window': ('Hello World · window',
                     'Opens a window titled “hello” with one heading.',
                     [('tsx', 'TSX', 'main.tsx'), ('jsx', 'JSX', 'main.jsx'),
                      ('lua', 'Lua', 'main.lua'), ('python', 'Python', 'main.py'),
                      ('java', 'Java', 'Main.java'), ('c', 'C', 'main.c')]),
}
# Larger images list their tables only: every field would not fit the page.
FIELD_LIMIT = 1024
# The appendix prints a byte view of each word only for images this small.
BYTE_VIEW_LIMIT = 4096
TABLES = ['Header', 'Text', 'Bytes', 'Signatures', 'Descriptors', 'Imports',
          'Modules', 'Functions', 'Resources', 'Entry', 'Locations']
# Field that starts a new record inside each table.
RECORD_FIELD = {
    'Text': 'units', 'Bytes': 'length', 'Signatures': 'parameters', 'Descriptors': 'count',
    'Imports': 'interface', 'Modules': 'identity', 'Functions': 'byte length', 'Resources': 'mime',
    'Locations': 'function',
}


class Page(Image):
    """Decoded image plus record spans for the interactive byte view."""

    def __init__(self, name: str, data: bytes, info: dict, reader: Path):
        self.function_table = {item['offset']: item for item in info['functionTable']}
        super().__init__(name, data, info)
        # Descriptor word index -> public type text of the exports naming it.
        self.descriptor_types: dict[int, list[str]] = {}
        self.export_types = {export['name']: export['type']
                             for module in info.get('modules', [])
                             for export in module['exports'] if 'type' in export}
        for module in info.get('modules', []):
            for export in module['exports']:
                if 'descriptor' in export:
                    types = self.descriptor_types.setdefault(export['descriptor'], [])
                    if export['type'] not in types:
                        types.append(export['type'])
        self.entries = descriptor_entries(self, reader)
        self.records = self.collect_records()
        self.labels = {rid: self.label(rid) for rid in sorted({r['rid'] for r in self.records.values()})}

    def collect_records(self) -> dict[int, dict]:
        """Map each field offset to the record it belongs to."""
        spans: list[tuple[int, int, str, str]] = []
        for table, field in RECORD_FIELD.items():
            if table == 'Descriptors':
                continue  # descriptor records come from the structural walk
            starts = [word['offset'] for word in self.words
                      if word['table'] == table and word['field'] == field]
            finish = self.end(table)
            for index, start in enumerate(starts):
                stop = starts[index + 1] if index + 1 < len(starts) else finish
                spans.append((start, stop, f'{table.lower()}-{index}', table))
        for ordinal, (at, start, stop, _) in enumerate(self.entries):
            spans.append((start, stop, f'descriptors-{ordinal}', 'Descriptors'))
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
            for word in self.words:
                if start <= word['offset'] < end:
                    records[word['offset']] = {'rid': rid, 'table': table, 'end': end}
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
            # Export records are numbered across all modules in file order.
            exports = [export for module in self.graph['modules'] for export in module['exports']]
            name = exports[index]['name']
            detail = self.export_types.get(name)
            return f'{name} → {detail}' if detail else f'{name} → {words[1]["value"]}'
        if table == 'descriptors':
            at = (words[0]['offset'] - self.start('Descriptors') - 4) // 4
            types = self.descriptor_types.get(at)
            return ' · '.join(types) if types else self.descriptor_shape(at)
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

    def start(self, table: str) -> int:
        return next(begin for name, begin, _ in self.tables if name == table)

    def descriptor_shape(self, at: int) -> str:
        position = self.start('Descriptors') + 4 * (at + 1)
        tag = int.from_bytes(self.data[position:position + 4], 'little')
        return f'{DESCRIPTOR_TAGS[tag]} · word {at}'


PUBLIC = ROOT / 'spec/zx-spec/src'
DESCRIPTOR_TAGS = {int(value): name.lower() for name, value in re.findall(
    r'ZX_TYPE_(\w+)\s*=\s*(\d+)', (PUBLIC / 'wire.h').read_text())}


def descriptor_entries(image: Page, reader: Path) -> list[tuple[int, int, int, int]]:
    """Use the checked-out public C99 reader for tags, lengths and optional fields."""
    begin = image.start('Descriptors') + 4
    end = image.end('Descriptors')
    result = subprocess.check_output(
        [reader, str(len(image.data)), str(image.info['version']),
         str(len(image.graph['text'])), str(begin - 4)], input=image.data)
    *starts, stop = [int(word) for word in result.splitlines()]
    if stop != end:
        raise SystemExit(f'{image.name}: descriptors end at {stop}, not at {end}')
    if image.info.get('descriptors', {}).get('count', 0) != len(starts):
        raise SystemExit(f'{image.name}: descriptor count differs from inspect')
    offsets = [begin + 4 * word for word in starts] + [end]
    return [(word, start, stop, int.from_bytes(image.data[start:start + 4], 'little'))
            for word, start, stop in zip(starts, offsets, offsets[1:])]


def hexword(data: bytes, offset: int) -> str:
    return data[offset:offset + 4].hex()


def word_button(image: Page, word: dict) -> str:
    record = image.records[word['offset']]
    detail = f'{word["field"]}: {word["value"]}'
    label = f'{word["offset"]:#05x} {word["table"]} {detail}'
    return (f'<button type="button" class="zx01-w t-{word["table"].lower()}" '
            f'data-image="{image.name}" '
            f'data-o="{word["offset"]}" data-t="{word["table"]}" data-r="{record["rid"]}" '
            f'data-v="{escape(detail)}" aria-label="{escape(label)}">'
            f'{image.data[word["offset"]:word["offset"] + word["size"]].hex()}</button>')


def byte_view(image: Page, view: str = 'hello') -> str:
    rows = []
    for start in range(0, len(image.data), 16):
        cells = ''.join(word_button(image, word) for word in image.words
                        if start <= word['offset'] < start + 16)
        rows.append(f'<div class="zx01-row"><span class="zx01-off">{start:#06x}</span>{cells}</div>')
    suffix = '' if view == 'hello' else f'-{view}'
    return (f'<div class="zx01-hex" id="zx01-hex{suffix}" data-detail="zx01-detail{suffix}" '
            f'data-image="{image.name}" role="group" '
            f'aria-label="Every field of {escape(image.name)}">{"".join(rows)}</div>')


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
            f'<button type="button" class="zx01-chip t-{table.lower()}" '
            f'data-image="{image.name}" data-r="{rid}">'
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
    """Diagram 1: the header and the tables, sized by hello.zx's real bytes."""
    total = len(image.data) - 16
    top = 30
    header = ('<g class="zx01-seg t-header" data-t="Header" '
              f'data-image="{image.name}" tabindex="0" role="button" '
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
            f'<g class="zx01-seg t-{name.lower()}" data-t="{name}" '
            f'data-image="{image.name}" tabindex="0" role="button" '
            f'aria-label="{name} table, bytes {start} to {stop - 1}, {label}">'
            f'<rect x="0" y="{top}" width="360" height="{height}" rx="4" />'
            f'<text x="8" y="{top + height / 2 + 4}" class="zx01-name">{name}</text>'
            f'<text x="352" y="{top + height / 2 + 4}" class="zx01-value" text-anchor="end">'
            f'{start:#06x}–{stop - 1:#06x} · {label}</text></g>')
        top += height + 4
    names = ', '.join(name for name, _, _ in list(image.tables)[1:])
    return svg(360, top, ''.join(bars),
               f'File layout of hello.zx: the 16-byte header, then {names}')


def references_svg(image: Page, import_example: Page) -> str:
    """Diagram 2: which table references which."""
    left, right = 10, 232
    nodes = {
        'Entry': (left, 16), 'Modules': (left, 78), 'Functions': (left, 140),
        'Locations': (left, 202), 'Imports': (left, 264), 'Resources': (left, 326),
        'Text': (right, 47), 'Signatures': (right, 109), 'Descriptors': (right, 171),
        'FunctionsR': (right, 233), 'Bytes': (right, 295), 'Core': (right, 357),
    }
    edges = [
        ('Entry', 'Modules', 'root'),
        ('Modules', 'Text', 'identity'),
        ('Modules', 'FunctionsR', 'initializer'),
        ('Modules', 'Descriptors', 'export type'),
        ('Functions', 'Text', 'name'),
        ('Functions', 'Signatures', 'signature'),
        ('Locations', 'FunctionsR', 'function'),
        ('Imports', 'Text', 'interface'),
        ('Imports', 'Signatures', 'signature'),
        ('Imports', 'Core', 'operation + ABI'),
        ('Resources', 'Text', 'mime'),
        ('Resources', 'Bytes', 'payload'),
        ('Descriptors', 'Text', 'names'),
        ('Descriptors', 'Descriptors', 'element · field · member'),
    ]
    shapes = []
    for name, (x, y) in nodes.items():
        label = {'Core': 'Core modules', 'FunctionsR': 'Functions'}.get(name, name)
        key = 'functions' if name == 'FunctionsR' else ('core' if name == 'Core' else name.lower())
        note = node_note(image, key)
        dashed = ' zx01-dashed' if name == 'Core' else ''
        shapes.append(
            f'<g class="zx01-node{dashed}" data-t="{node_table(name)}" '
            f'data-image="{image.name}" tabindex="0" role="button" '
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
            # A same-column edge inside the right column loops around the
            # nodes' left side so it stays inside the drawing.
            looped = x2 == x1 and x1 > 190
            if looped:
                start = (x1, y1 + (12 if y1 == y2 else 23))
                stop = (x2, y2 + (36 if y1 == y2 else 23))
                bend = x1 - 34
            arrows.append(
                f'<path class="zx01-edge" d="M {start[0]} {start[1]} C {bend} {start[1]}, '
                f'{bend} {stop[1]}, {stop[0]} {stop[1]}" />')
            # Each group of outgoing labels stacks in fixed slots; same-column
            # edges get theirs beside the nodes, others centered in the gap.
            if looped:
                pos = (bend - 4, (start[1] + stop[1]) / 2 - 4)
                anchor = 'end'
            elif x2 == x1:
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
    return svg(380, 419, ''.join(arrows) + ''.join(shapes) + ''.join(labels),
               'How the ZX01 tables reference each other') + caption


def node_table(name: str) -> str:
    return {'FunctionsR': 'Functions', 'Core': 'Modules'}.get(name, name)


def node_note(image: Page, table: str) -> str:
    if table == 'core':
        return 'one C99 module each'
    nouns = {'text': 'string', 'bytes': 'blob', 'signatures': 'signature',
             'descriptors': 'type record', 'imports': 'import', 'modules': 'module',
             'functions': 'function', 'resources': 'resource', 'entry': 'entry',
             'locations': 'location'}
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
<figcaption>Each host needs providers for the operations the image imports.
<a href="#appendix">See what the standalone reader checks</a>.</figcaption>
</figure>'''


def encoding_figure(image: Page) -> str:
    """The compact instruction header, drawn from a real instruction."""
    step = next(item for item in image.instructions if item['op'] == 'text.const')
    data = step['bytes']
    header = int.from_bytes(data[:2], 'little')
    return f'''<figure class="zx01-word-figure">
<div><span>bits 15–14</span><b>{plural(step['count'], 'operand')}</b><code>{header >> 14}</code></div>
<div><span>bits 13–12</span><b>operand width</b><code>{step['width']} bytes</code></div>
<div><span>bits 11–7</span><b>result type</b><code>{(header >> 7) & 31}</code></div>
<div><span>bits 6–0</span><b>opcode</b><code>{header & 127}</code></div>
<figcaption>The <a href="#reference/opcode-{step['opcode']}"><code>{step['op']}</code></a> header <code>{data[:2].hex(' ')}</code> at {step['offset']:#x} reads text pool
entry {step['values'][0]} with result type <code>{escape(step['type'])}</code>.</figcaption></figure>'''


def section(anchor: str, title: str, text: str, body: list[str]) -> list[str]:
    anchor = f'appendix/sdk-{anchor}'
    return ([f'<section aria-labelledby="{anchor}"><h2 id="{anchor}">{title}</h2>'
             f'<p>{text}</p>', *body, '</section>'])


def fact_chips(image: Page) -> str:
    version = image.info['version']
    chips = [
        ('magic', image.data[:4].hex(' ')),
        ('revision', f'{version} · typed exports (rev 1: none)'
         if version >= 2 else f'{version} · no typed exports'),
        ('example', f'{image.name} · {len(image.data)} bytes'),
        ('sha256', image.info['sha256'][:12] + '…'),
    ]
    return ' '.join(f'<span class="zx01-fact"><b>{name}</b> {escape(value)}</span>'
                    for name, value in chips)


def details(summary: str, body: str) -> str:
    return f'<details><summary>{summary}</summary>{body}</details>'


def detail_hint(view: str, print: bool) -> list[str]:
    if print:
        return []
    suffix = '' if view == 'hello' else f'-{view}'
    return [f'<p class="zx01-detail" aria-live="polite" id="zx01-detail{suffix}">Select a '
            'word, diagram segment or record.</p>']


def typed_exports_figure(image: Page) -> str:
    """The guest library's typed exports, straight from the descriptor table."""
    entries = image.entries
    starts = {entry[0]: ordinal for ordinal, entry in enumerate(entries)}
    rows = []
    for module in image.info['modules']:
        for export in module['exports']:
            if 'descriptor' not in export:
                continue
            if export['descriptor'] not in starts:
                raise SystemExit(f'{image.name}: export {export["name"]} names descriptor '
                                 f'word {export["descriptor"]}, where no entry starts')
            ordinal = starts[export['descriptor']]
            _, first, stop, tag = entries[ordinal]
            rows.append(
                f'<tr><th scope="row"><code>{escape(export["name"])}</code></th>'
                f'<td><code>{escape(export["type"])}</code></td>'
                f'<td>entry {ordinal} · {DESCRIPTOR_TAGS[tag]} · bytes '
                f'{first:#x}–{stop - 1:#x}</td></tr>')
    body = ''.join(rows)
    summary = (f'The descriptor table holds {plural(len(entries), "entry")} in '
               f'{plural(image.info["descriptors"]["words"], "word")}; each entry is '
               'self-delimiting. <a href="#rules/encoding">Read the descriptor rules</a>.')
    return (f'<figure class="zx01-exports"><table class="zx01-exports-table"><thead>'
            '<tr><th scope="col">Export</th><th scope="col">Public type</th>'
            '<th scope="col">Descriptor entry</th></tr></thead>'
            f'<tbody>{body}</tbody></table>'
            f'<figcaption>{summary}</figcaption></figure>')


def build_sections(hello: Page, guest: Page,
                   print: bool) -> list[str]:
    wrap = (lambda summary, body: details(summary, body)) if not print else \
           (lambda summary, body: f'<div class="zx01-open"><h3>{summary}</h3>{body}</div>')
    parts = len(hello.tables)
    return [
        *section('layout', 'File layout',
                 f'Here is <a href="assets/hello.zx">hello.zx</a> in {parts} parts. '
                 'The header comes first. Entry points to the root module. Each other '
                 'part starts with a count. These bytes come from '
                 f'<code>{EXAMPLE.relative_to(ROOT)}</code>.'
                 + ('' if print else ' Select any word, segment or record to see its partner.'),
                 [f'<p class="zx01-facts">{fact_chips(hello)}</p>', layout_svg(hello), byte_view(hello), *detail_hint('hello', print),
                  record_chips(hello)]),
        *section('references', 'Table references',
                 'Indices start at zero and point into other tables. '
                 '<code>0xffffffff</code> marks an absent optional field. Module export '
                 'records in revision 2 can also name an entry in the Descriptors table for '
                 'their public type.',
                 [references_svg(hello, guest)]),
        *section('typed-exports', 'Typed exports',
                 'In this example, each export names a descriptor entry. Its public '
                 'type travels with the image. Hosts can bind calls without the source, and '
                 'editors show real signatures. '
                 f'<code>{IMPORT_EXAMPLE.relative_to(ROOT)}</code> — a module-library '
                 f'guest compiled by this checkout — is such a module'
                 + (f'; its <a href="assets/{guest.name}">{guest.name}</a> is below.'
                    if len(guest.data) <= BYTE_VIEW_LIMIT else
                    f'. Download its <a href="assets/{guest.name}">{guest.name}</a> '
                    f'({len(guest.data):,} bytes in {plural(len(guest.graph["modules"]), "module")}).'),
                 [typed_exports_figure(guest),
                  *([byte_view(guest, 'guest'), *detail_hint('guest', print), record_chips(guest)]
                    if len(guest.data) <= BYTE_VIEW_LIMIT else [])]),
        *section('machine', 'Execution model',
                 'Instructions use typed registers. Each runtime owns one linear memory. '
                 'Shared operations live in C99 core modules.',
                 [machine_svg(hello)]),
        *section('instructions', 'Instructions',
                 'Take apart one instruction from hello.zx. '
                 '<a href="#reference">Look up the wire definitions</a>.',
                 [encoding_figure(hello)]),
        *section('targets', 'One image, every target',
                 'The file stays the same. Each host supplies its own execution path and providers.',
                 [targets_figure(hello)]),
        *section('verify', 'Verification',
                 'See the <a href="#rules/verification-and-errors">verification rules</a> '
                 'and the <a href="#rules/reference-vector">reference vector</a>.', []),
        *section('build', 'Build and inspect',
                 'The commands below rebuild the exact images shown on this page.',
                 [wrap('Build, inspect and run the examples',
                       '<pre tabindex="0" aria-label="Build, inspect and run the hello '
                       'example"><code class="language-sh">./ziran build '
                       'examples/hello-window/main.tsx -o build/hello.zx\n'
                       './ziran inspect build/hello.zx --details\n'
                       './ziran inspect build/hello.zx --graph\n'
                       './ziran run build/hello.zx\n'
                       './ziran build examples/module-libraries/embedded-guest.tsx '
                       '-o build/guest.zx\n'
                       './ziran inspect build/guest.zx --details\n'
                       './ziran inspect build/guest.zx --graph</code></pre>'
                       '<p>The first image opens a window titled “hello” with one '
                       'heading; its sha256 is <code>{sha}</code>. The guest’s exports '
                       'carry the typed signatures shown above; its sha256 is '
                       '<code>{guest}</code>.</p>'.format(sha=hello.info['sha256'],
                                                          guest=guest.info['sha256']))]),
    ]


def example_revision(folder: Path) -> str:
    """The SDK commit that last changed a clean, committed example folder."""
    relative = folder.relative_to(ROOT).as_posix()
    git = ['git', '-C', str(ROOT)]
    if subprocess.run([*git, 'status', '--porcelain', '--', relative],
                      capture_output=True, text=True, check=True).stdout:
        raise SystemExit(f'Commit {relative} before publishing its images')
    return subprocess.run([*git, 'log', '-1', '--format=%H', '--', relative],
                          capture_output=True, text=True, check=True).stdout.strip()


def example_variant(image: Image, variant: str, language: str, source: Path, url: str) -> dict:
    """One language's image: its source, tables and, when small, every decoded field."""
    record = {'key': variant, 'language': language, 'file': image.name,
              'bytes': len(image.data), 'sha256': hashlib.sha256(image.data).hexdigest(),
              'source': {'name': source.name, 'url': url, 'text': source.read_text(encoding='utf-8')},
              'modules': [module['identity'] for module in image.graph['modules']],
              'functions': len(image.graph['functions']),
              'tables': [{'table': name, 'offset': start, 'bytes': end - start}
                         for name, start, end in image.tables]}
    if len(image.data) <= FIELD_LIMIT:
        record['fields'] = [{'offset': word['offset'], 'bytes': word['size'], 'table': word['table'],
                             'field': word['table'] + ' · ' + word['field'],
                             'hex': image.data[word['offset']:word['offset'] + word['size']].hex(),
                             'meaning': str(word['value'])} for word in image.words]
    return record


def explore_examples(work: Path, write=False):
    """Compile each SDK example in every language with this checkout's compiler."""
    for key, (title, description, variants) in EXPLORE.items():
        if key == 'hello-world':
            expected = [('typescript', 'main.ts'), ('tsx', 'main.tsx'), ('javascript', 'main.js'),
                        ('lua', 'main.lua'), ('python', 'main.py'), ('java', 'main.java'),
                        ('c', 'main.c')]
            if [(variant, entry) for variant, _, entry in variants] != expected:
                raise SystemExit('Hello World must compare all seven entries against main.ts')
        folder = ROOT / 'examples' / key
        base = f'{SDK_REPO}/src/commit/{example_revision(folder)}/examples/{key}'
        records, outputs, first = [], {}, None
        for variant, language, entry in variants:
            path = work / key / f'{variant}.zx'
            path.parent.mkdir(parents=True, exist_ok=True)
            run('encode', folder / entry, '-o', path)
            image = Image(path.name, path.read_bytes(), inspect(path))
            record = example_variant(image, variant, language, folder / entry, f'{base}/{entry}')
            tables = {name: image.data[start:end] for name, start, end in image.tables}
            if first is None:
                first = tables
            else:
                record['differs'] = [name for name in TABLES
                                     if (name in first or name in tables)
                                     and first.get(name) != tables.get(name)]
            if key == 'hello-world':
                stem = Path(entry).stem
                if record['modules'] != [stem] or tables['Locations'] != bytes(4):
                    raise SystemExit(f'{entry} requires one root named {stem} and no locations')
                if outputs:
                    reference = next(iter(outputs.values()))
                    original = records[0]['modules'][0]
                    if stem == original:
                        if image.data != reference:
                            raise SystemExit(f'{entry} differs in {record["differs"]}')
                    else:
                        # Check the exact identity payload. No other text or bytes can differ.
                        start = image.strings[image.graph['text'].index(stem)] + 4
                        end = start + len(stem)
                        if (record['differs'] != ['Text'] or len(stem) != len(original)
                                or image.data[start:end] != stem.encode('ascii')
                                or reference[start:end] != original.encode('ascii')
                                or image.data[:start] != reference[:start]
                                or image.data[end:] != reference[end:]):
                            raise SystemExit(f'{entry} differs beyond its entry filename stem')
                        record['differenceReason'] = (
                            f'The Text table preserves the entry filename stem “{stem}” '
                            f'from {entry}. The reference uses “{original}”. All other bytes match.')
            records.append(record)
            outputs[path.name] = image.data
        manifest = {'format': 1, 'title': title, 'description': description,
                    'source': base, 'variants': records}
        outputs['example.json'] = (json.dumps(manifest, ensure_ascii=False, indent=2) + '\n').encode()
        target = PUBLIC_SPEC / 'examples' / key
        if write:
            target.mkdir(exist_ok=True)
            for stale in set(p.name for p in target.iterdir()) - set(outputs):
                (target / stale).unlink()
        for name, data in outputs.items():
            path = target / name
            if write:
                path.write_bytes(data)
            elif not path.exists() or path.read_bytes() != data:
                raise SystemExit(f'Stale compiler example: {path}; run scripts/site_zx_examples.py --write-explore')


def appendix(vector, write_explore=False):
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        (work / 'library.zx').write_bytes(vector)
        mutated = bytearray(vector)
        mutated[12:16] = bytes(4)  # The superseded feature word must be rejected.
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
        reader = work / 'descriptor-index'
        subprocess.run(['cc', '-std=c99', '-I', PUBLIC, ROOT / 'scripts/site_zx_descriptors.c',
                        '-o', reader], check=True)
        hello = Page('hello.zx', *images['hello.zx'], reader)
        guest = Page('guest.zx', *images['guest.zx'], reader)
        explore_examples(work, write_explore)

    def render(printing):
        return ('<div class="zx01-body"><h2>Inside two SDK examples</h2>'
                + ''.join(build_sections(hello, guest, print=printing)) + '</div>')

    return render, {'assets/hello.zx': hello.data, 'assets/guest.zx': guest.data}


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description='Refresh current compiler examples in the public spec')
    parser.add_argument('--write-explore', action='store_true')
    args = parser.parse_args()
    appendix((PUBLIC_SPEC / 'examples/library.zx').read_bytes(), args.write_explore)
