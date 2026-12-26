"""Refresh XLSX placement tables and independent XMLSchema witnesses from ECMA ZIPs.

Run with a directory containing ecma1.zip and ecma4.zip from office.SOURCES.
Only local declarations reached from a part root with a schema-valid example
and two schema-invalid controls enter the witness set.
"""
from collections import deque
from copy import deepcopy
import gzip
from hashlib import sha256
import io
import json
from pathlib import Path
import sys
import tempfile
import zipfile

from lxml import etree as ET

import office

HERE = Path(__file__).resolve().parent
HEADER = HERE.parents[2] / 'src/documents/xlsx_fields.h'
DATA = HERE / 'spreadsheet_placements.jsonl.gz'
PARTS = {'sml': None, 'dml-main': {'theme', 'themeManager', 'themeOverride', 'tblStyleLst'},
         'dml-chart': {'chartSpace', 'userShapes'}, 'dml-spreadsheetDrawing': {'wsDr'},
         'dml-diagram': {'dataModel', 'colorsDef', 'styleDef', 'layoutDef'}}


def kind(node):
    return ET.QName(node).localname


def qualified(node, name):
    prefix, _, local = name.rpartition(':')
    return node.nsmap[prefix or None], local


class Schema:
    def __init__(self, folder, parts=PARTS, dependencies=('dml-chartDrawing', 'shared-commonSimpleTypes',
                                                        'shared-relationshipReference'), *, validate=True):
        self.trees = {p.stem: ET.parse(str(p)).getroot() for p in sorted(folder.glob('*.xsd'))
                      if p.stem in parts or p.stem in dependencies}
        self.ns = {root: root.get('targetNamespace') for root in self.trees.values()}
        self.index = {(kind(n), self.ns[root], n.get('name')): n for root in self.ns for n in root
                      if isinstance(n.tag, str) and n.get('name')}
        self.roots = [n for key, names in parts.items() for n in self.trees[key].findall('{*}element')
                      if names is None or n.get('name') in names]
        self.validators = {self.ns[self.trees[key]]: ET.XMLSchema(self.trees[key]) for key in parts if validate}
        self.edges = {}
        queue = deque(self.roots)
        self.paths = {n: [n] for n in queue}
        while queue:
            n = queue.popleft()
            self.edges[n] = list(self.children(n))
            for child in self.edges[n]:
                if child not in self.paths:
                    self.paths[child] = self.paths[n] + [child]
                    queue.append(child)
        # Compute a finite minimal choice even for recursive drawing and pivot types.
        self.cost = {n: float('inf') for n in self.edges}
        while True:
            changed = False
            for n, children in reversed(self.edges.items()):
                costs = [self.cost[c] * int(c.get('minOccurs', '1')) for c in children if self.required(c)]
                cost = 1 + (min(costs) if costs and kind(n) == 'choice' else sum(costs))
                if cost < self.cost[n]:
                    self.cost[n] = cost
                    changed = True
            if not changed:
                break

    @staticmethod
    def required(n):
        return n.get('use') == 'required' if kind(n) == 'attribute' else n.get('minOccurs') != '0'

    def children(self, n):
        if kind(n) == 'attribute':
            return
        ref = n.get('ref')
        if ref and kind(n) != 'element':
            yield self.index[kind(n), *qualified(n, ref)]
            return
        if ref:
            n = self.index['element', *qualified(n, ref)]
        typ = n.get('type') or n.get('base')
        if typ:
            target = self.index.get(('complexType', *qualified(n, typ)))
            if target is not None:
                yield target
        for child in n:
            if isinstance(child.tag, str) and kind(child) not in ('annotation', 'simpleType', 'any', 'anyAttribute'):
                yield child

    def tag(self, n):
        if n.get('ref'):
            return qualified(n, n.get('ref'))
        return ('' if kind(n) == 'attribute' else self.ns[n.getroottree().getroot()]), n.get('name')

    def fields(self, n):
        for child in self.roots if n is None else self.edges[n]:
            if kind(child) in ('element', 'attribute'):
                yield child
            else:
                yield from self.fields(child)

    def value(self, n, typ):
        if not typ:
            return '1'
        ns, local = qualified(n, typ)
        if local == 'ST_Guid':
            return '{00000000-0000-0000-0000-000000000000}'
        if local in ('ST_Ref', 'ST_CellRef', 'ST_Sqref'):
            return 'A1'
        if local == 'ST_RelationshipId':
            return 'rId1'
        st = self.index.get(('simpleType', ns, local))
        if st is not None:
            for facet in ['enumeration', 'minInclusive', 'length', 'pattern']:
                f = st.find('{*}restriction/{*}' + facet)
                if f is not None:
                    v = f.get('value')
                    if facet == 'length':
                        return '00' * int(v)
                    if facet == 'pattern':
                        if '%' in v:
                            return '10%'
                        break
                    return v
            for sub in st:
                for key in ('base', 'itemType', 'memberTypes'):
                    if sub.get(key):
                        return self.value(sub, sub.get(key).split()[0])
        return {'dateTime': '2001-01-01T00:00:00Z', 'date': '2001-01-01', 'hexBinary': '01',
                'base64Binary': 'YQ==', 'string': 'Data', 'token': 'Data'}.get(local, '1')

    def example(self, path):
        target = path[-1]
        forced = dict(zip(path, path[1:]))
        hit = []

        def emit(n, parent, follow):
            k = kind(n)
            if k in ('element', 'attribute'):
                tag = str(ET.QName(*self.tag(n))) if self.tag(n)[0] else n.get('name')
                if follow and n is target:
                    hit.append((parent, tag))
                if k == 'attribute':
                    parent.set(tag, n.get('fixed') or self.value(n, n.get('type')))
                    return
                parent = ET.Element(tag) if parent is None else ET.SubElement(parent, tag)
                if not self.edges[n] and n.get('type'):
                    parent.text = self.value(n, n.get('type'))
            if k == 'extension' and kind(n.getparent()) == 'simpleContent':
                parent.text = self.value(n, n.get('base'))
            wanted = forced.get(n) if follow else None
            children = self.edges[n]
            if k == 'choice' and children:
                children = [wanted if wanted is not None else min(children, key=self.cost.get)]
            for child in children:
                if child is wanted or self.required(child) or k == 'choice':
                    for i in range(max(1, int(child.get('minOccurs', '1')))):
                        emit(child, parent, child is wanted and i == 0)
            return parent

        root = emit(path[0], None, True)
        return root, *hit[0]

    def witnesses(self, edition):
        files = {tree: key for key, tree in self.trees.items()}
        drawing = self.ns[self.trees['dml-main']]
        for n, path in self.paths.items():
            if len(path) == 1 or kind(n) not in ('attribute', 'element') or not n.get('name'):
                continue
            names = [a.get('name') for a in n.iterancestors() if a.get('name')]
            feature = '/'.join([edition, files[n.getroottree().getroot()] + '.xsd', *reversed(names),
                                kind(n) + ':' + n.get('name')])
            root, parent, tag = self.example(path)
            validator = self.validators[ET.QName(root).namespace]
            if not validator.validate(root):
                continue
            valid = ET.tostring(root, encoding='unicode')
            moved = ET.Element(ET.QName(drawing, 'themeManager'))
            foreign = str(ET.QName('urn:foreign', n.get('name')))
            if kind(n) == 'attribute':
                moved.set(tag, parent.get(tag))
                parent.set(foreign, parent.attrib.pop(tag))
            else:
                member = parent.find(tag)
                moved.append(deepcopy(member))
                member.tag = foreign
            if self.validators[drawing].validate(moved) or validator.validate(root):
                continue
            yield [feature, ET.QName(parent).localname, valid, ET.tostring(moved, encoding='unicode'),
                   ET.tostring(root, encoding='unicode')]


def table(schemas, header=HEADER, generator='spreadsheet_xsd.py'):
    # One state per content model. Dispatch on the full expanded name at each depth.
    spaces = {'': 0}
    states = {(None, None): 0}
    entries = []
    offsets = [0]
    queue = deque([(None, None)])
    while queue:
        schema, model = queue.popleft()
        fields = {}
        for s in schemas if schema is None else [schema]:
            for field in s.fields(model) if model is not False else ():
                ns, local = s.tag(field)
                attr = kind(field) == 'attribute'
                target = 0
                if not attr:
                    key = (s, next(iter(s.edges[field]), False))
                    if key not in states:
                        states[key] = len(states)
                        queue.append(key)
                    target = states[key]
                name = (spaces.setdefault(ns, len(spaces)), int(attr), local)
                if fields.setdefault(name, target) != target:
                    raise ValueError(name)
        entries.extend(f'  {{"{name}", {ns}, {attr}, {target}}},' for (ns, attr, name), target in sorted(fields.items()))
        offsets.append(len(entries))
    if len(entries) >= 65536 or len(spaces) >= 256:
        raise ValueError('placement table exceeds field widths')
    lines = [f'/* Generated by tests/coverage/standards/{generator}. */', '// clang-format off',
             'static const XmlSpace namespaces[] = {']
    lines.extend(f'  {{"{uri}", "", {i}}},' for uri, i in spaces.items() if i)
    lines.extend(['  {NULL, NULL, 0}', '};', 'static const Field fields[] = {', *entries, '};',
                  'static const uint16_t offsets[] = {'])
    lines.extend('  ' + ', '.join(map(str, offsets[i:i+12])) + ',' for i in range(0, len(offsets), 12))
    header.write_text('\n'.join([*lines, '};', '// clang-format on', '']))


def refresh(cache):
    schemas = []
    rows = {}
    for edition in ('ecma1.zip', 'ecma4.zip'):
        source = (cache / edition).read_bytes()
        if sha256(source).hexdigest() != office.SOURCES[edition]['sha256']:
            raise ValueError(edition)
        with zipfile.ZipFile(io.BytesIO(source)) as outer, tempfile.TemporaryDirectory() as tmp:
            member, = [m for m in outer.namelist() if 'XMLSchema' in m]
            with zipfile.ZipFile(io.BytesIO(outer.read(member))) as archive:
                for name in archive.namelist():
                    if name.endswith('.xsd'):
                        (Path(tmp) / Path(name).name).write_bytes(archive.read(name))
            schema = Schema(Path(tmp))
            schemas.append(schema)
            for row in schema.witnesses(edition):
                rows.setdefault(row[0], row)
    table(schemas)
    with gzip.GzipFile(DATA, 'wb', mtime=0) as out:
        for key in sorted(rows):
            out.write((json.dumps(rows[key], separators=(',', ':')) + '\n').encode())
    print(len(rows), 'validated placement examples')


if __name__ == '__main__':
    refresh(Path(sys.argv[1]))
