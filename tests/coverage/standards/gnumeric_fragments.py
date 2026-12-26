"""Generate XMLSchema witnesses for Gnumeric 1.12.57 and a portable field model."""
import gzip
from hashlib import sha256
import json
from pathlib import Path
import sys
import tempfile

from lxml import etree as ET

import office
import ooxml_models
from ooxml_fragments import Examples, X
import spreadsheet_fragments as fragments
from spreadsheet_xsd import kind

HERE = Path(__file__).resolve().parent
DATA = HERE / 'gnumeric_fragments.jsonl.gz'
HEADER = HERE.parents[2] / 'src/documents/gnumeric_models.h'
NS = 'http://www.gnumeric.org/v10.dtd'


class Samples(Examples):
    def tag(self, node):
        if node.get('form') == 'unqualified':
            return '', node.get('name')
        return super().tag(node)

    def value(self, node, typ):
        values = {'CellRef': 'A1', 'SolverSide': 'B3', 'color': 'FF:00:FF',
                  'offsets': '1 2 3 4', 'anchor_type': '1 2 3 4'}
        return values.get(typ.split(':')[-1], super().value(node, typ))


def prepare(raw, folder):
    root = ET.fromstring(raw)
    # Preserve inventory paths before giving anonymous types stable local names.
    paths = {}
    for node in root.xpath('//*[@name]'):
        parents = [p.get('name') for p in node.iterancestors() if p.get('name')]
        key = '/'.join(['gnumeric.xsd', *reversed(parents), kind(node) + ':' + node.get('name')])
        paths.setdefault(key, node)
    for i, node in enumerate(root.xpath('//xs:complexType[not(@name)] | //xs:simpleType[not(@name)]', namespaces={'xs': X[1:-1]})):
        name = f'Local{i}'
        node.getparent().set('type', 'gnm:' + name)
        node.set('name', name)
        root.append(node)
    # Global Workbook element and its type have separate XSD symbol spaces.
    root.find(X + 'complexType[@name="Workbook"]').set('name', 'WorkbookType')
    root.find(X + 'element[@name="Workbook"]').set('type', 'gnm:WorkbookType')
    models = {(NS, n.get('name')): n for n in root if n.get('name')}
    ooxml_models.write_models(models, HEADER, 'gnumeric_fragments.py from Gnumeric 1.12.57 gnumeric.xsd (GPL)')
    for (_, name), decl in models.items():
        if kind(decl) == 'element':
            continue
        wrapper = ET.SubElement(root, X + 'element', name='_case_' + name)
        if kind(decl).endswith('Type'):
            wrapper.set('type', 'gnm:' + name)
        else:
            ET.SubElement(ET.SubElement(wrapper, X + 'complexType'), decl.tag, ref='gnm:' + name)
    tree = root.getroottree()
    tree.write(str(folder / 'gnumeric.xsd'))
    samples = Samples(folder, {'gnumeric': None}, (), validate=False)
    parsed = samples.trees['gnumeric']
    return samples, ET.XMLSchema(root), {k: parsed.xpath(tree.getpath(n), namespaces=root.nsmap)[0] for k, n in paths.items()}


def example(samples, check, node):
    decl = node
    while decl.getparent().tag != X + 'schema':
        decl = decl.getparent()
    name = decl.get('name')
    wrapper = name if kind(decl) == 'element' else '_case_' + name
    root, hits = samples.sample(samples.index['element', NS, wrapper], None if node is decl else node)
    check.assertValid(root)
    positive = ET.tostring(root, encoding='unicode')
    if hits:
        parent, attr = hits[0]
        if attr:
            parent.set('Unknown' + node.get('name'), parent.attrib.pop(attr))
        else:
            parent.tag = ET.QName(NS, 'Unknown' + node.get('name'))
    elif kind(decl) == 'element':
        root.tag = '{urn:foreign}' + name
    elif kind(decl) == 'simpleType':
        root.text = '!invalid!'
    elif name == 'GOLine':
        ET.SubElement(root, 'unexpected')
    else:
        root.set('unexpected', '1')
    if check.validate(root):
        raise ValueError('Invalid control accepted')
    return [NS, kind(node), name, positive, ET.tostring(root, encoding='unicode')]


def refresh(path):
    raw = path.read_bytes()
    if sha256(raw).hexdigest() != office.SOURCES['gnumeric.xsd']['sha256']:
        raise ValueError('Unexpected Gnumeric schema')
    with tempfile.TemporaryDirectory() as tmp:
        samples, check, paths = prepare(raw, Path(tmp))
        rows = []
        for key, node in sorted(paths.items()):
            try:
                rows.append([key, *example(samples, check, node)])
            except Exception as error:
                raise ValueError(key) from error
    if set(paths) != wanted():
        raise ValueError(set(paths) ^ wanted())
    with gzip.GzipFile(DATA, 'wb', mtime=0) as out:
        for row in rows:
            out.write((json.dumps(row, separators=(',', ':')) + '\n').encode())


def wanted():
    inventory = json.loads((HERE.parent / 'gnumeric/inventory.json').read_text())
    return {r['id'] for r in inventory['features']} - {r['id'] for r in office.inventory('gnumeric')}


def execute(folder, results, artifacts):
    check = fragments.build(folder, artifacts, 'gnumeric')
    fragments.compare(check, wanted(), results, artifacts, DATA, 'Gnumeric')


if __name__ == '__main__':
    refresh(Path(sys.argv[1]))
