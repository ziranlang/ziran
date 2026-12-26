"""Compile named ECMA XML models for the portable fragment reader (no fixtures)."""
import json
from pathlib import Path
import sys
import tempfile

from lxml import etree as ET

from ooxml_structure import XML, unpack
from spreadsheet_xsd import kind, qualified

HEADER = Path(__file__).resolve().parents[3] / 'src/documents/ooxml_models.h'
XS = 'http://www.w3.org/2001/XMLSchema'
BUILTINS = {
    'boolean': 'true|false|1|0', 'dateTime': r'-?[0-9]{4,}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}(\.[0-9]+)?(Z|[+-][0-9]{2}:[0-9]{2})?',
    'hexBinary': '([a-fA-F0-9]{2})*', 'base64Binary': '[A-Za-z0-9+/= \\t\\r\\n]*',
    'NCName': '[A-Za-z_][A-Za-z0-9_.-]*', 'ID': '[A-Za-z_][A-Za-z0-9_.-]*',
    'language': '[A-Za-z]{1,8}(-[A-Za-z0-9]{1,8})*',
    'double': r'([+-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)([Ee][+-]?[0-9]+)?|-?INF|NaN)',
    'decimal': r'[+-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)',
    'string': '', 'token': '', 'anyURI': '',
}
BUILTINS['float'] = BUILTINS['double']
for name in ('integer', 'long', 'int', 'byte', 'short', 'unsignedByte', 'unsignedShort',
             'unsignedInt', 'unsignedLong', 'positiveInteger', 'nonNegativeInteger'):
    BUILTINS[name] = '[+-]?[0-9]+' if name in ('integer', 'long', 'int', 'byte', 'short') else '[+]?[0-9]+'


def qname(n, ref):
    return (XML, ref[4:]) if ref.startswith('xml:') else qualified(n, ref)


def compile_models(cache):
    models = {}
    for source in ('ecma1.zip', 'ecma2.zip', 'ecma4.zip'):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            unpack(cache, source, folder)
            for path in sorted(folder.glob('*.xsd')):
                tree = ET.parse(str(path)).getroot()
                uri = tree.get('targetNamespace')
                for n in tree:
                    if n.get('name'):
                        models[uri, n.get('name')] = n
                        for i, alt in enumerate(n.findall('{*}union/{*}simpleType')):
                            models[uri, f'#{n.get("name")}.{i}'] = alt
    write_models(models, HEADER, 'tests/coverage/standards/ooxml_models.py from ECMA-376')


def write_models(models, header, source):
    spaces = {'': 0}
    keys = sorted(set(models) | {(XS, key) for key in BUILTINS})
    ids = {key: i for i, key in enumerate(keys, 1)}
    members, rules = [], []

    def space(uri):
        return spaces.setdefault(uri, len(spaces))

    def fields(node):
        # Expand groups and extensions at the current depth. An element starts
        # a fresh context even when its content recursively refers to this type.
        for child in node:
            if not isinstance(child.tag, str):
                continue
            op = kind(child)
            if op in ('element', 'attribute'):
                attr = op == 'attribute'
                if child.get('ref'):
                    uri, name = qname(child, child.get('ref'))
                    target = ids.get((uri, name), 0)
                else:
                    root = child.getroottree().getroot()
                    form = child.get('form', root.get(op + 'FormDefault'))
                    uri = root.get('targetNamespace') if form == 'qualified' else ''
                    name = child.get('name')
                    target = ids[qname(child, child.get('type'))] if child.get('type') else 0
                yield (space(uri), name, 'REQUIRED' if child.get('use') == 'required' else 'ATTR' if attr else 'CHILD', target)
            elif op in ('group', 'attributeGroup'):
                yield from fields(models[qname(child, child.get('ref'))])
            elif op == 'extension':
                base = qname(child, child.get('base'))
                if kind(node) == 'simpleContent':
                    yield (0, '', 'CONTENT', ids[base])
                else:
                    yield from fields(models[base])
                yield from fields(child)
            elif op == 'anyAttribute':
                yield (0, child.get('namespace', '##any'), 'ANY_ATTRIBUTE', 0)
            elif op == 'any':
                ns = child.get('namespace', '##any')
                yield (0 if ns == '##any' else space('' if ns == '##local' else ns), ns, 'ANY', 0)
            elif op in ('choice', 'sequence', 'all', 'simpleContent', 'complexContent'):
                yield from fields(child)
            elif op != 'annotation':
                raise ValueError(op)

    for uri, name in keys:
        start = len(members)
        data, base = '', 0
        if uri == XS:
            op, data = 'LEXICAL', BUILTINS[name]
        else:
            node = models[uri, name]
            op = kind(node)
            if op in ('element', 'attribute'):
                op = 'ELEMENT' if op == 'element' else 'ATTRIBUTE'
                base = ids[qname(node, node.get('type'))] if node.get('type') else ids[XS, 'string']
            elif op == 'simpleType':
                body, = [n for n in node if isinstance(n.tag, str) and kind(n) != 'annotation']
                op = kind(body).upper()
                if op == 'UNION':
                    for i, alt in enumerate(body.findall('{*}simpleType')):
                        members.append((0, '', 'ALTERNATIVE', ids[uri, f'#{name}.{i}']))
                    for ref in body.get('memberTypes', '').split():
                        members.append((0, '', 'ALTERNATIVE', ids[qname(body, ref)]))
                elif op == 'LIST':
                    base = ids[qname(body, body.get('itemType'))]
                elif op == 'RESTRICTION':
                    base = ids[qname(body, body.get('base'))]
                    for facet in body:
                        if isinstance(facet.tag, str) and facet.get('value') is not None:
                            value = facet.get('value')
                            if kind(facet) == 'pattern':
                                # Translate XSD class subtraction for ASCII MIME tokens.
                                if name == 'ST_ContentType':
                                    token = r"[A-Za-z0-9!#$%&'*+.^_`|~-]+"
                                    value = token + '/' + token + r'(\s*;\s*' + token + '=(' + token + r'|"[^"\r\n]*"))*'
                                elif name == 'ST_Value':
                                    value = r'[0-9]{4}(-[0-9]{2}(-[0-9]{2}(T[0-9]{2}:[0-9]{2}(:[0-9]{2}(\.[0-9]+)?)?(Z|[+-][0-9]{2}:[0-9]{2}))?)?)?'
                            members.append((0, value, kind(facet).upper(), 0))
            else:
                op = 'OBJECT'
                members.extend(dict.fromkeys(fields(node)))
        rules.append((space(uri), name, op, base, start, len(members) - start, data))
    if max(len(members), len(rules)) >= 65535 or len(spaces) >= 255:
        raise ValueError('OOXML model limits exceeded')
    with header.open('w') as out:
        out.write(f'/* Generated by {source}. */\n// clang-format off\n')
        out.write('static const XmlSpace spaces[] = {\n')
        for uri, number in spaces.items():
            if number:
                out.write(f'  {{"{uri}", "", {number}}},\n')
        out.write('  {NULL, NULL, 0}\n};\nstatic const Member members[] = {\n')
        for ns, value, op, ref in members:
            out.write(f'  {{{ns}, {json.dumps(value, ensure_ascii=False)}, F_{op}, {ref}}},\n')
        out.write('};\nstatic const Model models[] = {\n  {0},\n')
        for ns, name, op, base, start, count, data in rules:
            out.write(f'  {{{ns}, "{name}", M_{op}, {base}, {start}, {count}, {json.dumps(data)}}},\n')
        out.write('};\n// clang-format on\n')
    print(len(rules), 'models,', len(members), 'members')


if __name__ == '__main__':
    compile_models(Path(sys.argv[1]))
