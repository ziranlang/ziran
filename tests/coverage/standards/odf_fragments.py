"""Generate native fragment patterns and compare named ODF content with Relax NG.

An XML container supplies a context for isolated attribute lists and text types.
The container's own name is immaterial to the native reader. The oracle dispatches
by that name to an unmodified OASIS definition. No package or layout credit is
implied by a fragment comparison.
"""
from collections import deque
from hashlib import sha256
import json
from lxml import etree as ET

import odf_structure as structure
from odf_structure import RNG, tag, office

MANIFEST = structure.SCHEMA.with_name('OpenDocument-v1.2-os-manifest-schema.rng')
HEADER = structure.HEADER.with_name('odf_grammar.h')


def schemas():
    raw = MANIFEST.read_bytes()
    if sha256(raw).hexdigest() != office.SOURCES['manifest-schema.rng']['sha256']:
        raise ValueError('Unexpected OASIS manifest schema')
    return {'schema.rng': structure.grammar(), 'manifest-schema.rng': ET.fromstring(
        raw, ET.XMLParser(remove_comments=True, no_network=True, resolve_entities=False))}


def oracle(root):
    # Give IDREF examples a real target outside the production under test.
    start = root.find(RNG + 'start')
    start.clear()
    document = ET.SubElement(start, RNG + 'element', name='document')
    attr = ET.SubElement(document, RNG + 'attribute', name='xml:id')
    ET.SubElement(attr, RNG + 'data', type='ID')
    choice = ET.SubElement(document, RNG + 'choice')
    for node in root.findall(RNG + 'define'):
        name = node.get('name')
        wrapper = ET.SubElement(choice, RNG + 'element', name='fragment-' + name)
        ET.SubElement(wrapper, RNG + 'ref', name=name)
    return ET.RelaxNG(root)


class Fragments(structure.Examples):
    def emit(self, node, parent, forced=False):
        if tag(node) == 'define' and node.get('name') == 'namespacedToken' and 'manifest' in self.ns:
            return 'manifest:sample'
        if tag(node) in ('attribute', 'element') and node.find(RNG + 'anyName') is not None:
            if tag(node) == 'attribute':
                parent.set('{urn:extension}label', 'value')
            else:
                child = ET.SubElement(parent, '{urn:extension}item', label='value')
                child.text = 'Embedded text'
            return ''
        return super().emit(node, parent, forced)

    def witness(self, definition):
        queue = deque([(definition,)])
        seen = set()
        while queue:
            path = queue.popleft()
            node = path[-1]
            if node in seen:
                continue
            seen.add(node)
            if tag(node) in ('attribute', 'element', 'data', 'value', 'text'):
                return path
            queue.extend(path + (n,) for n in self.children[node])
        return (definition,)

    def fixtures(self, path, check):
        self.target = None
        self.serial = 0
        self.forced = dict(zip(path, path[1:]))
        self.leaf = path[-1]
        name = path[0].get('name')
        doc = ET.Element('document')
        doc.set(self.qname('xml:id'), 'ref')
        wrapper = ET.SubElement(doc, 'fragment-' + name, nsmap=self.ns)
        text = self.emit(path[0], wrapper, True)
        if name == 'office-document-content' and tag(self.leaf) == 'element':
            body = wrapper[0].find(self.qname('office:body'))
            body.clear()
            content = ET.SubElement(body, self.qname('office:' + self.kind))
            if self.kind == 'text':
                p = ET.SubElement(content, self.qname('text:p'))
                p.text = 'Before '
                span = ET.SubElement(p, self.qname('text:span'))
                span.text = 'inside'
                span.tail = ' after'
            elif self.kind == 'spreadsheet':
                table = ET.SubElement(content, self.qname('table:table'))
                table.set(self.qname('table:name'), 'Data')
                ET.SubElement(table, self.qname('table:table-column'))
                row = ET.SubElement(table, self.qname('table:table-row'))
                ET.SubElement(row, self.qname('table:table-cell'))
            else:
                page = ET.SubElement(content, self.qname('draw:page'))
                page.set(self.qname('draw:master-page-name'), 'Default')
        if text:
            wrapper.text = text
        if name == 'anyElements':
            nested = ET.SubElement(wrapper[0], '{urn:extension}nested')
            nested.text = 'inside'
            nested.tail = 'after'
        if not check.validate(doc):
            raise ValueError((name, ET.tostring(wrapper, encoding='unicode')[-180:], str(check.error_log[0])))
        positive = ET.tostring(wrapper)
        if self.target is not None:
            if tag(self.leaf) == 'attribute':
                self.target.set('{urn:wrong}field', self.target.attrib.pop(self.qname(self.leaf.get('name'))))
            else:
                self.target.tag = '{urn:wrong}field'
        elif name == 'mathMarkup':
            # The grammar allows all well-formed content, including mixed math.
            ET.SubElement(wrapper, '{urn:extension}math').text = 'x + y'
            if not check.validate(doc):
                raise ValueError(check.error_log[0])
            return [positive, ET.tostring(wrapper), positive[:-1]], [True, True, False], 'wildcard and truncated XML'
        elif name == 'anyElements':
            wrapper[0].tail = 'outside'
        elif name == 'anyAttListOrElements':
            wrapper.text = 'unexpected text'
        elif text:
            wrapper.text = '!!invalid!!'
            if check.validate(doc):
                wrapper.text = text
                ET.SubElement(wrapper, 'unexpected')
        else:
            ET.SubElement(wrapper, 'unexpected')
        if check.validate(doc):
            raise ValueError((name, 'mutation still valid', ET.tostring(wrapper)[-160:]))
        return [positive, ET.tostring(wrapper)], [True, False], self.leaf.get('name') or text or tag(self.leaf)


def probes(remaining, kind):
    for source, root in schemas().items():
        examples = Fragments(root, None)
        examples.kind = kind
        check = oracle(root)
        for name, definition in examples.defs.items():
            for node in definition.iter():
                if tag(node) not in ('define', 'element', 'attribute') or not node.get('name'):
                    continue
                feature = source + '/' + structure.declaration(node).split('/', 1)[1]
                if feature not in remaining:
                    continue
                path = examples.witness(node) if node is definition else (*reversed(list(node.iterancestors())[:-1]), node)
                yield feature, source, name, examples.fixtures(path, check)
                remaining.remove(feature)
    if remaining:
        raise ValueError(sorted(remaining)[:10])


# Lexical screening for fragment import. Calendar ranges and cross-document
# references require a complete document validator and are outside this check.
DATE = r'-?[0-9]{4,}-[0-9]{2}-[0-9]{2}'
TIME = r'[0-9]{2}:[0-9]{2}:[0-9]{2}(\.[0-9]+)?'
ZONE = r'(Z|[+-][0-9]{2}:[0-9]{2})?'
NUMBER = r'[+-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)'
NCNAME = r'[A-Za-z_][A-Za-z0-9_.-]*'
TYPES = {'ID': NCNAME, 'IDREF': NCNAME, 'IDREFS': NCNAME + '( +' + NCNAME + ')*',
         'NCName': NCNAME, 'integer': '[+-]?[0-9]+', 'nonNegativeInteger': '[+]?[0-9]+',
         'positiveInteger': '[+]?0*[1-9][0-9]*', 'double': '(' + NUMBER + '([eE][+-]?[0-9]+)?|-?INF|NaN)',
         'decimal': NUMBER, 'date': DATE + ZONE, 'dateTime': DATE + 'T' + TIME + ZONE,
         'time': TIME + ZONE, 'duration': r'-?P[0-9YMDTHS.]+', 'language': '[a-zA-Z]{1,8}(-[a-zA-Z0-9]{1,8})*',
         'base64Binary': '[a-zA-Z0-9+/ =]*', 'anyURI': '', 'string': '', 'token': '', 'QName': NCNAME + ':' + NCNAME}


def lexical(node):
    params = {n.get('name'): n.text for n in node}
    if 'pattern' in params:
        return (params['pattern'].replace(r'[\i-[:]]', '[A-Za-z_]').replace(r'[\c-[:]]', '[A-Za-z0-9_.-]')
                .replace('$', r'\$'))
    if 'length' in params:
        return '.{' + params['length'] + '}'
    if 'minLength' in params:
        return '.{' + params['minLength'] + ',}'
    return TYPES[node.get('type')]


def generated_header():
    roots = schemas()
    spaces = {'xml': 'http://www.w3.org/XML/1998/namespace'}
    names = {(source, d.get('name')): i for i, (source, d) in enumerate(
        (s, n) for s, root in roots.items() for n in root.findall(RNG + 'define'))}
    rules, indices, children, definitions = [], {}, [], []

    def compile_node(node):
        kind = tag(node)
        nodes = [n for n in node if n.tag.startswith(RNG)]
        value = None
        if kind == 'ref':
            return names[source, node.get('name')]
        if kind in ('element', 'attribute'):
            value = node.get('name')
            if not value:
                value = '|'.join(n.text for n in nodes.pop(0).findall(RNG + 'name')) or '*'
        elif kind == 'data':
            value = lexical(node)
            nodes = []
        elif kind == 'value':
            value = node.text or ''
        elif kind == 'define':
            kind = 'group'
        args = tuple(compile_node(child) for child in nodes)
        key = kind, value, args
        if key not in indices:
            indices[key] = len(names) + len(rules)
            rules.append(f'  {{PAT_{kind.upper()}, {len(children)}, {len(args)}, {json.dumps(value) if value is not None else "NULL"}}},')
            children.extend(args)
        return indices[key]

    for source, root in roots.items():
        spaces.update((p, u) for p, u in root.nsmap.items() if p)
        for d in root.findall(RNG + 'define'):
            definitions.append((source, d.get('name'), compile_node(d)))
    if max(len(children), len(names) + len(rules)) >= 65536:
        raise ValueError('ODF grammar exceeds 16-bit index')
    lines = ['/* Generated by tests/coverage/standards/odf_fragments.py. Do not edit.']
    for path in (structure.SCHEMA, MANIFEST):
        notice = path.read_text().split('<!--', 1)[1].split('-->', 1)[0].strip()
        lines.extend(' * ' + line.strip() if line.strip() else ' *' for line in notice.splitlines())
    lines.extend([' */', '// clang-format off', 'static const XmlSpace spaces[] = {'])
    lines.extend(f'  {{"{uri}", "{p}", {i}}},' for i, (p, uri) in enumerate(sorted(spaces.items()), 1))
    lines.extend(['  {NULL, NULL, 0}', '};', 'static const Pattern grammar[] = {'])
    lines.extend(f'  {{PAT_REF, {index}, {int(s != "schema.rng")}, "{name}"}},' for s, name, index in definitions)
    lines.extend(rules)
    lines.extend(['};', 'static const uint16_t arguments[] = {'])
    for i in range(0, len(children), 12):
        lines.append('  ' + ', '.join(map(str, children[i:i + 12])) + ',')
    return '\n'.join([*lines, '};', '// clang-format on', ''])


if __name__ == '__main__':
    HEADER.write_text(generated_header())


def measure(native, data, results, artifacts, kind):
    if HEADER.read_text() != generated_header():
        raise ValueError('Stale ODF grammar table, run odf_fragments.py')
    remaining = {row['id'] for row in data['features']} - {row['feature'] for row in results}
    for feature, source, name, (samples, expected, witness) in probes(remaining, kind):
        actual = [native.odf_check_fragment(source == 'manifest-schema.rng', name.encode(), raw, len(raw))
                  for raw in samples]
        key = feature + '/fragment'
        artifacts[key] = sha256(b''.join(sha256(raw).digest() for raw in samples)).hexdigest()
        state = 'pass' if actual == expected else 'fail'
        detail = (f'ODF 1.2 fragment import, {source} production {name}, witness {witness!r}. '
                  f'Relax NG {expected!r}\nNative {actual!r}')
        results.append(dict(id=key, feature=feature, status=state, backends={'c99/native': state}, detail=detail))
