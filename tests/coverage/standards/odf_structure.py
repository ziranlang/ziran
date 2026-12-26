"""ODF 1.2 structural reader tests and portable parent/member table generation.

The table is a projection of the grammar (legal direct children and attributes).
The oracle is the full, unmodified OASIS grammar evaluated by libxml2. Never
infer text, rendering, type, or full Relax NG conformance from a placement test.
"""
from collections import defaultdict, deque
from hashlib import sha256
from pathlib import Path

from lxml import etree as ET

import office

SCHEMA = office.HERE / 'upstream/OpenDocument-v1.2-os-schema.rng'
HEADER = Path(__file__).resolve().parents[3] / 'src/documents/odf_structure.h'
RNG = '{http://relaxng.org/ns/structure/1.0}'


def grammar():
    data = SCHEMA.read_bytes()
    if sha256(data).hexdigest() != office.SOURCES['schema.rng']['sha256']:
        raise ValueError('Unexpected OASIS document schema')
    return ET.fromstring(data, ET.XMLParser(remove_comments=True, no_network=True, resolve_entities=False))


def tag(node):
    return node.tag.removeprefix(RNG)


def declaration(node):
    parents = [n.get('name') for n in node.iterancestors() if n.get('name')]
    return '/'.join(['schema.rng', *reversed(parents), tag(node) + ':' + node.get('name')])


DATA = {'dateTime': '2020-01-02T03:04:05', 'date': '2020-01-02', 'time': '03:04:05',
        'duration': 'PT3S', 'integer': '2', 'nonNegativeInteger': '2', 'positiveInteger': '2',
        'double': '1', 'decimal': '0.5', 'base64Binary': 'YWJj', 'language': 'en',
        'anyURI': 'logo.png', 'IDREF': 'ref', 'IDREFS': 'ref'}
VALUES = {'cellAddress': '.A1', 'cellRangeAddress': '.A1:.B2', 'point3D': '(1cm 2cm 3cm)',
          'clipShape': 'rect(1cm,2cm,3cm,4cm)', 'nonNegativePixelLength': '3px',
          'countryCode': 'UK', 'languageCode': 'en', 'scriptCode': 'Latn', 'character': 'Z',
          'length': '1cm', 'nonNegativeLength': '2cm', 'positiveLength': '3cm',
          'percent': '20%', 'zeroToHundredPercent': '50%', 'signedZeroToHundredPercent': '15%',
          'relativeLength': '2*', 'color': '#123456', 'SafeCURIE': '[text:value]',
          'points': '0,0 2,3', 'vector3D': '(1 2 3)', 'namespacedToken': 'text:sample',
          'boolean': 'true', 'textEncoding': 'UTF-8', 'extrusionOrigin': '0.25'}


class Examples:
    """Find a short derivation containing a particular declaration, completing
    mandatory siblings with finite alternatives. The independent grammar must
    validate the whole part before the example can enter the measurement.
    """
    def __init__(self, root, kind):
        self.root = root
        self.ns = {k: v for k, v in root.nsmap.items() if k}
        self.ns['xml'] = 'http://www.w3.org/XML/1998/namespace'
        self.defs = {n.get('name'): n for n in root.findall(RNG + 'define')}
        self.kind = kind
        self.children = {}
        for node in root.iter():
            if tag(node) == 'ref':
                children = [self.defs[node.get('name')]]
            elif kind and node.get('name') == 'office-body-content':
                children = [node.find(f'.//{RNG}element[@name="office:{kind}"]')]
            else:
                children = [n for n in node if n.tag.startswith(RNG)]
            self.children[node] = children
        self.cost = {}
        # Fixed point also covers recursive grammar productions, e.g. nested lists.
        while True:
            changed = False
            for node in reversed(list(self.children)):
                children = self.children[node]
                if tag(node) in ('optional', 'zeroOrMore'):
                    value = 1
                elif tag(node) == 'choice':
                    value = min((self.cost.get(n, 10**6) for n in children), default=10**6) + 1
                else:
                    value = 1 + sum(self.cost.get(n, 10**6) for n in children)
                if value < self.cost.get(node, 10**6):
                    self.cost[node] = value
                    changed = True
            if not changed:
                break

    def qname(self, name):
        prefix, local = name.split(':', 1)
        return '{' + self.ns[prefix] + '}' + local

    def paths(self):
        queue = deque((self.defs['office-document-' + part], ()) for part in ('content', 'styles'))
        seen = set()
        while queue:
            node, path = queue.popleft()
            if node in seen:
                continue
            seen.add(node)
            path += (node,)
            if node.get('name') and tag(node) in ('element', 'attribute'):
                yield path
            queue.extend((child, path) for child in self.children[node])

    def render(self, path):
        self.target = None
        self.serial = 0
        self.forced = dict(zip(path, path[1:]))
        self.leaf = path[-1]
        wrapper = ET.Element('wrapper', nsmap=self.ns)
        self.emit(path[0], wrapper, True)
        return wrapper[0], self.target

    def emit(self, node, parent, forced=False):
        kind, name = tag(node), node.get('name')
        chosen = self.forced.get(node) if forced else None
        children = self.children[node]
        if kind in ('optional', 'zeroOrMore') and chosen is None:
            return ''
        if kind == 'define' and name in VALUES:
            return VALUES[name]
        if kind == 'choice':
            child = chosen if chosen is not None else min(children, key=lambda n: self.cost.get(n, 10**6))
            return self.emit(child, parent, chosen is not None)
        if kind == 'data':
            if node.get('type') == 'ID':
                self.serial += 1
                return f'item{self.serial}'
            return DATA.get(node.get('type'), 'Sample')
        if kind == 'value':
            return node.text or ''
        if kind == 'text':
            return 'Example'
        if kind in ('element', 'attribute'):
            if not name:
                name = node.findtext(f'{RNG}choice/{RNG}name')
                if not name:
                    return ''
                children = children[1:]
            if kind == 'element':
                parent = ET.SubElement(parent, self.qname(name))
            if forced and node is self.leaf:
                self.target = parent
        text = ' '.join(value for child in children if (value := self.emit(child, parent, child is chosen)))
        if kind == 'attribute':
            parent.set(self.qname(name), text)
            return ''
        if kind == 'element':
            if text:
                parent.text = text
            return ''
        return text


def direct_members(root):
    """Union legal members across alternatives and repeated element names.

    This deliberately does not project cardinality or ordering into the table.
    Wildcards accept an arbitrary subtree, including embedded math markup.
    """
    definitions = {n.get('name'): n for n in root.findall(RNG + 'define')}

    def names(node):
        if node.get('name'):
            return [node.get('name')]
        return [n.text for n in node.findall(f'{RNG}choice/{RNG}name')] or ['*']

    members = defaultdict(set)
    for owner in root.iter(RNG + 'element'):
        stack = list(owner)
        seen = set()
        while stack:
            node = stack.pop()
            if node in seen:
                continue
            seen.add(node)
            if tag(node) == 'ref':
                stack.append(definitions[node.get('name')])
            elif tag(node) in ('element', 'attribute'):
                for parent in names(owner):
                    for child in names(node):
                        members[parent].add((child, tag(node) == 'attribute'))
            else:
                stack.extend(node)
    return members


def generated_header(root):
    members = direct_members(root)
    keys = sorted(set(members) | {key for pairs in members.values() for key, _ in pairs})
    ids = {key: index for index, key in enumerate(keys)}
    assert keys[0] == '*'
    entries, offsets, ranges = [], {}, []
    for key in keys:
        values = tuple(sorted(2 * ids[child] + int(attr) for child, attr in members[key]))
        if values not in offsets:
            offsets[values] = len(entries)
            entries.extend(values)
        ranges.append((key, offsets[values], len(values)))
    if max(len(entries), len(keys) * 2) >= 65536:
        raise ValueError('ODF placement index exceeds uint16_t')
    notice = SCHEMA.read_text().split('<!--', 1)[1].split('-->', 1)[0].strip()
    lines = ['/* Generated by tests/coverage/standards/odf_structure.py. Do not edit.',
             *(' * ' + line.strip() if line.strip() else ' *' for line in notice.splitlines()),
             ' */', '// clang-format off', 'static const XmlSpace odf_namespaces[] = {']
    for i, (prefix, uri) in enumerate(sorted((p, u) for p, u in root.nsmap.items() if p), 1):
        lines.append(f'  {{"{uri}", "{prefix}", {i}}},')
    lines.extend(['  {NULL, NULL, 0}', '};', 'static const OdfName odf_names[] = {'])
    lines.extend(f'  {{"{key}", {start}, {count}}},' for key, start, count in ranges)
    lines.extend(['};', 'static const uint16_t odf_members[] = {'])
    for i in range(0, len(entries), 12):
        lines.append('  ' + ', '.join(map(str, entries[i:i + 12])) + ',')
    lines.extend(['};', '// clang-format on', ''])
    return '\n'.join(lines)


def probes(kind, already_tested):
    """Keep one result per distinct owner/member pair and inventory ID.

    The native table is deliberately not consulted to choose a negative case.
    libxml2 must accept the complete positive part and reject both mutations.
    """
    root = grammar()
    if HEADER.read_text() != generated_header(root):
        raise ValueError('Stale ODF placement table, run odf_structure.py')
    grammar_check = ET.RelaxNG(root)
    examples = Examples(root, kind)
    prefixes = {uri: prefix for prefix, uri in examples.ns.items()}
    seen = set()
    measured = set(already_tested)

    def canonical(node):
        key = ET.QName(node)
        return prefixes[key.namespace] + ':' + key.localname

    for path in examples.paths():
        leaf = path[-1]
        feature = declaration(leaf)
        if feature in measured:
            continue
        doc, target = examples.render(path)
        attr = tag(leaf) == 'attribute'
        member = leaf.get('name')
        key = examples.qname(member)
        if target is None or (attr and key not in target.attrib):
            continue
        parent = target if attr else target.getparent()
        if parent is None or parent.tag == 'wrapper':
            continue
        owner = canonical(parent)
        if (owner, member, attr) in seen:
            continue
        part = 'styles.xml' if canonical(doc) == 'office:document-styles' else 'content.xml'
        positive = ET.tostring(doc)
        if not grammar_check.validate(ET.fromstring(positive)):
            continue
        # Place exactly this member, with the same value/subtree, under the
        # part root. Use office:body or office:styles for root-owned members.
        if parent is doc:
            alternate = doc.find(examples.qname('office:body' if part == 'content.xml' else 'office:styles'))
            if alternate is None or alternate is target:
                continue
        else:
            alternate = doc
        if attr:
            if key in alternate.attrib:
                continue
            alternate.set(key, target.attrib.pop(key))
        else:
            position = parent.index(target)
            alternate.insert(0, target)
        misplaced = ET.tostring(doc)
        if grammar_check.validate(ET.fromstring(misplaced)):
            continue
        if attr:
            target.set(key, alternate.attrib.pop(key))
        else:
            parent.insert(position, target)
        # Also check that the original parent does not accept arbitrary ODF
        # fields. Use a known name of the same kind from a different context.
        other = 'office:mimetype' if attr else 'office:document-settings'
        if attr:
            parent.set(examples.qname(other), 'application/vnd.oasis.opendocument.text')
        else:
            parent.insert(0, ET.Element(examples.qname(other)))
        unrelated = ET.tostring(doc)
        if grammar_check.validate(ET.fromstring(unrelated)):
            continue
        seen.add((owner, member, attr))
        measured.add(feature)
        yield (feature, part, owner, member, attr, positive, misplaced, canonical(alternate), unrelated, other)


if __name__ == '__main__':
    HEADER.write_text(generated_header(grammar()))
