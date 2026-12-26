"""Generate named OOXML fragment screens and independent XMLSchema comparisons.

Run with the pinned ECMA archive directory. A synthetic outer tag lets libxml2
validate a named type or group without constructing an enclosing package. Global
elements retain their declared names. The C reader does not use the synthetic
name to identify types. Tests pass a namespace and production explicitly.
"""
from collections import deque
import ctypes as ct
from hashlib import sha256
import subprocess
from pathlib import Path
import gzip
import json
import sys
import tempfile

from lxml import etree as ET

from ooxml_structure import DocumentSchema, XML, HERE, unpack
from spreadsheet_xsd import kind, qualified

XS = 'http://www.w3.org/2001/XMLSchema'
X = '{' + XS + '}'
HEADER = HERE.parents[2] / 'src/documents/ooxml_models.h'
DATA = HERE / 'ooxml_fragments.jsonl.gz'
EDITION = ('ecma1.zip', 'ecma2.zip', 'ecma4.zip')


def prepare(folder, edition, include_sml=False):
    if edition == 'ecma2.zip':
        # Core properties import optional Dublin Core fields outside the ECMA
        # inventory. Scope this fragment to OPC-owned fields, with xml:lang.
        path = folder / 'opc-coreProperties.xsd'
        tree = ET.parse(str(path))
        for n in tree.findall(X + 'import'):
            if n.get('namespace') == XML:
                n.set('schemaLocation', 'xml.xsd')
            else:
                tree.getroot().remove(n)
        for n in tree.findall('.//' + X + 'element[@ref]'):
            if n.get('ref').startswith(('dc:', 'dcterms:')) and n.get('minOccurs') == '0':
                n.getparent().remove(n)
        tree.write(str(path))
        xml = ET.parse(str(folder / 'xml.xsd'))
        ET.SubElement(xml.getroot(), X + 'attribute', name='lang', type='xs:language')
        xml.write(str(folder / 'xml.xsd'))
    master = ET.Element(X + 'schema', nsmap={'xs': XS})
    parts = {}
    for path in sorted(folder.glob('*.xsd')):
        if path.stem == 'xml' or (path.stem == 'sml' and not include_sml):
            continue
        tree = ET.parse(str(path))
        root = tree.getroot()
        parts[path.stem] = None
        ET.SubElement(master, X + 'import', namespace=root.get('targetNamespace'), schemaLocation=path.name)
        for n in list(root):
            if not n.get('name') or kind(n) == 'element':
                continue
            name = n.get('name')
            wrapper = ET.SubElement(root, X + 'element', name='_case_' + name)
            if kind(n) in ('complexType', 'simpleType'):
                wrapper.set('type', name)
            else:
                content = ET.SubElement(wrapper, X + 'complexType')
                ref = ET.SubElement(content, n.tag, ref=name)
                if kind(n) == 'attribute':
                    ref.set('use', 'required')
        tree.write(str(path))
    (folder / 'master.xml').write_bytes(ET.tostring(master))
    return parts


class Examples(DocumentSchema):
    def tag(self, node):
        if kind(node) == 'attribute' and not node.get('ref') and node.get('form') == 'qualified':
            return self.ns[node.getroottree().getroot()], node.get('name')
        return super().tag(node)

    def children(self, node):
        # A wildcard is an actual particle in a minimal valid example.
        yield from super().children(node)
        yield from node.findall(X + 'any')

    def value(self, node, typ):
        local = (typ or '').split(':')[-1]
        samples = {'ST_Guid': '{ABCDEF01-2345-6789-ABCD-EF0123456789}', 'ST_UniversalMeasure': '12pt',
                   'ST_PositiveUniversalMeasure': '12pt', 'ST_Cy': '1.2500', 'ST_Error': '0x00000123',
                   'ST_ContentType': 'application/xml', 'ST_Extension': 'xml', 'ST_Format': 'YYYY-MM-DD',
                   'ST_Value': '2000-02-23', 'ST_Cnf': '101010101010', 'ST_Char': 'x',
                   'ST_DepthPercentWithSymbol': '75%', 'ST_DepthPercent': '75%',
                   'ST_TextBulletSize': '50%', 'ST_TextBulletSizePercent': '50%', 'NCName': 'Alpha', 'ID': 'entry',
                   'ST_AxisUnit': '1', 'ST_PictureStackUnit': '1', 'ST_FixedAngle': '1200'}
        if local in samples:
            return samples[local]
        return super().value(node, typ)

    def sample(self, wrapper, target):
        # Find the declared field through groups and extensions, never a matching
        # local name in an unrelated branch. Force optional members when probing.
        queue = deque([(wrapper,)])
        seen = set()
        while queue:
            path = queue.popleft()
            n = path[-1]
            if n is target or target is None:
                break
            if n in seen or (len(path) > 1 and kind(n) in ('element', 'attribute')):
                continue
            seen.add(n)
            queue.extend((*path, child) for child in self.edges[n])
        else:
            raise ValueError(target.get('name'))
        forced = dict(zip(path, path[1:]))
        hit = []

        def emit(n, parent, follow):
            k = kind(n)
            if k == 'any':
                namespace = n.get('namespace', '##any')
                if namespace == '##any':
                    # Strict wildcards need a declared element, including in VML equations.
                    ET.SubElement(parent, ET.QName(self.ns[self.trees['shared-math']], 'oMath'))
                elif namespace == '##local':
                    ET.SubElement(parent, 'extension')
                else:
                    ET.SubElement(parent, ET.QName(namespace, 'extension'))
                return
            if k in ('element', 'attribute'):
                ns, local = self.tag(n)
                tag = str(ET.QName(ns, local)) if ns else local
                decl = self.index.get((k, ns, local), n) if n.get('ref') else n
                if k == 'attribute':
                    parent.set(tag, decl.get('fixed') or self.value(decl, decl.get('type')))
                    if n is target and follow:
                        hit.append((parent, tag))
                    return
                parent = ET.Element(tag) if parent is None else ET.SubElement(parent, tag)
                if n is target and follow:
                    hit.append((parent, None))
                if not self.edges[n] and decl.get('type'):
                    parent.text = self.value(decl, decl.get('type'))
            if k == 'extension' and kind(n.getparent()) == 'simpleContent':
                parent.text = self.value(n, n.get('base'))
            wanted = forced.get(n) if follow else None
            children = self.edges[n]
            if k == 'choice' and children:
                children = [wanted if wanted is not None else min(children, key=self.cost.get)]
            for child in children:
                if child is wanted or self.required(child) or k == 'choice':
                    for i in range(max(1, int(child.get('minOccurs', '1')))):
                        emit(child, parent, child is wanted and not i)
            return parent
        root = emit(wrapper, None, True)
        return root, hit

    def fixtures(self, source, check):
        for filename, tree in self.trees.items():
            if filename == 'xml':
                continue
            ns = self.ns[tree]
            for decl in tree:
                name = decl.get('name')
                if not name or name.startswith('_case_'):
                    continue
                category = kind(decl)
                wrapper = self.index['element', ns, name if category == 'element' else '_case_' + name]
                fields = [n for n in decl.iterdescendants() if n.get('name') and kind(n) in ('attribute', 'element')]
                for target in [None, *fields]:
                    label = category + ':' + name if target is None else name + '/' + kind(target) + ':' + target.get('name')
                    feature = f'{source}/{filename}.xsd/{label}'
                    if feature not in self.remaining:
                        continue
                    selected = target
                    if selected is None and fields and name != 'EG_BlockLevelElts':
                        selected = fields[0]
                    root, hit = self.sample(wrapper, selected)
                    if not check.validate(root):
                        yield feature, str(check.error_log[0])
                        continue
                    positive = ET.tostring(root, encoding='unicode')
                    if target is not None:
                        owner, attr = hit[0]
                        if attr:
                            owner.set('{urn:foreign}' + target.get('name'), owner.attrib.pop(attr))
                        else:
                            owner.tag = '{urn:foreign}' + target.get('name')
                    elif category == 'element':
                        root.tag = '{urn:foreign}' + name
                    elif category == 'simpleType':
                        root.text = '!invalid!'
                        if check.validate(root):
                            root.text = self.value(wrapper, name)
                            ET.SubElement(root, 'unexpected')
                    else:
                        root.set('{urn:foreign}unexpected', '1')
                    if check.validate(root):
                        yield feature, 'Unexpected mutation accepted'
                        continue
                    negative = ET.tostring(root, encoding='unicode')
                    yield feature, [ns, category, name, positive, negative]


def uncovered():
    remaining = set()
    for suite in ('docx', 'pptx'):
        inventory = json.loads((HERE.parent / suite / 'inventory.json').read_text())
        keys = {row['id'] for row in inventory['features'] if not row['id'].startswith('reader/')}
        with gzip.open(HERE / 'ooxml_placements.jsonl.gz') as placements:
            keys -= {r[1] for r in map(json.loads, placements) if r[0] == suite}
        with (HERE / 'ooxml_properties.jsonl').open() as properties:
            keys -= {r[1] for r in map(json.loads, properties) if r[0] == suite}
        remaining.update(keys)
    return remaining


def refresh(cache, editions):
    corpus = {}
    for edition in editions:
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            unpack(cache, edition, folder)
            parts = prepare(folder, edition)
            model = Examples(folder, parts, ('xml',), validate=False)
            model.remaining = uncovered()
            print(edition, 'compiling XMLSchema', flush=True)
            check = ET.XMLSchema(file=str(folder / 'master.xml'))
            errors = {}
            rows = {}
            for key, case in model.fixtures(edition, check):
                if isinstance(case, str):
                    errors.setdefault(case.split(':ERROR:')[-1], key)
                else:
                    rows[key] = case
            print(edition, len(rows), 'validated', len(errors), 'distinct errors', flush=True)
            for error, key in list(errors.items())[:30]:
                print(key, error[:200], flush=True)
            if errors:
                raise ValueError('Unverified fixtures for ' + edition)
            corpus.update(rows)
            del check, model
    if tuple(editions) == EDITION:
        if set(corpus) != uncovered():
            raise ValueError(sorted(uncovered() ^ set(corpus))[:20])
        with gzip.GzipFile(DATA, 'wb', mtime=0) as out:
            for key in sorted(corpus):
                out.write((json.dumps([key, *corpus[key]], separators=(',', ':')) + '\n').encode())


def build(folder, artifacts):
    lib = Path(folder) / 'ooxml-fragment.so'
    exports = lib.with_suffix('.map')
    exports.write_text('{ global: ooxml_check_fragment; local: *; };')
    subprocess.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-fPIC', '-shared',
                    '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections,-z,defs',
                    f'-Wl,--version-script={exports}', 'src/documents/ooxml_fragment.c',
                    'modules/spreadsheet/xml.c', '-o', str(lib)], cwd=HERE.parents[2], check=True)
    artifacts['fragment-reader'] = sha256(lib.read_bytes()).hexdigest()
    check = ct.CDLL(str(lib)).ooxml_check_fragment
    check.argtypes = [ct.c_char_p, ct.c_char_p, ct.c_char_p, ct.c_size_t]
    return check


def measure(check, wanted, artifacts):
    remaining = set(wanted)
    seen = set()
    with gzip.open(DATA, 'rt') as corpus:
        for line in corpus:
            feature, uri, category, name, positive, negative = json.loads(line)
            if feature not in remaining:
                continue
            remaining.remove(feature)
            pair = [positive.encode(), negative.encode()]
            digest = sha256(b''.join(sha256(xml).digest() for xml in pair)).hexdigest()
            if digest in seen or positive == negative:
                raise ValueError(f'Duplicate fragment evidence: {feature}')
            seen.add(digest)
            actual = [check(uri.encode(), name.encode(), xml, len(xml)) for xml in pair]
            key = feature + '/fragment'
            artifacts[key] = digest
            state = 'pass' if actual == [1, 0] else 'fail'
            detail = (f'{category} {name} in {uri}. Isolated fragment, valid and invalid. '
                      f'XMLSchema expected [1, 0]. Native reader observed {actual}.')
            yield dict(id=key, feature=feature, status=state, backends={'c99/native': state}, detail=detail)
    if remaining:
        raise ValueError(f'No fragment evidence: {sorted(remaining)[:8]}')


if __name__ == '__main__':
    refresh(Path(sys.argv[1]), sys.argv[2:] or EDITION)
