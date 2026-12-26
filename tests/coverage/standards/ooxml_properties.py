"""Derive isolated property locations from pinned OOXML schemas, offline after refresh."""
from collections import deque
from copy import deepcopy
from hashlib import sha256
import io
import json
from pathlib import Path
import zipfile

from lxml import etree as ET

import office

SCHEMAS = {'w': 'wml', 'p': 'pml', 'a': 'dml-main', 'c': 'dml-chart',
           's': 'shared-commonSimpleTypes'}
ROOTS = {
    'docx': {'w:document': '', 'w:styles': 'styles', 'w:numbering': 'numbering',
             'w:settings': 'settings', 'w:fonts': 'fontTable', 'w:webSettings': 'webSettings',
             'w:comments': 'comments', 'w:footnotes': 'footnotes', 'w:endnotes': 'endnotes',
             'a:theme': 'theme', 'c:chartSpace': 'chart'},
    'pptx': {'p:presentation': '', 'p:sld': 'slide', 'p:sldMaster': 'slideMaster',
             'p:sldLayout': 'slide/slideLayout', 'p:presentationPr': 'presProps',
             'p:viewPr': 'viewProps', 'p:cmLst': 'slide/comments', 'p:cmAuthorLst': 'commentAuthors',
             'p:notes': 'slide/notesSlide', 'a:theme': 'slideMaster/theme',
             'a:tblStyleLst': 'tableStyles', 'c:chartSpace': 'slide/chart'},
}


def schemas(cache, edition):
    publication = cache / edition
    if sha256(publication.read_bytes()).hexdigest() != office.SOURCES[edition]['sha256']:
        raise ValueError(edition)
    with zipfile.ZipFile(publication) as outer:
        member, = [m for m in outer.namelist() if 'XMLSchema' in m]
        with zipfile.ZipFile(io.BytesIO(outer.read(member))) as archive:
            return {key: ET.fromstring(archive.read(name + '.xsd'), ET.XMLParser(no_network=True, resolve_entities=False))
                    for key, name in SCHEMAS.items()}


def locations(trees, name):
    # Find one shortest root-to-attribute path per local declaration. Follow groups
    # and type extensions without introducing fictitious elements in the XML.
    index = {(ns, ET.QName(e).localname, e.get('name')): e for ns, tree in trees.items()
             for e in tree if isinstance(e.tag, str) and e.get('name')}
    queue = deque()
    for root in ROOTS[name]:
        ns, local = root.split(':')
        queue.append((ns, index[ns, 'element', local], root))
    seen = set()
    while queue:
        ns, node, path = queue.popleft()
        if node in seen:
            continue
        seen.add(node)
        kind = ET.QName(node).localname
        if kind == 'attribute':
            if node.get('name') and node.get('type'):
                owner = next(a.get('name') for a in node.iterancestors() if a.get('name'))
                yield ns, owner, path, node.get('name'), node.get('type')
            continue
        ref = node.get('ref') or node.get('type') or node.get('base')
        if ref:
            prefix, _, key = ref.rpartition(':')
            target = (prefix or ns, kind if node.get('ref') else 'complexType', key)
            if target in index:
                queue.appendleft((target[0], index[target], path))
        for child in node:
            if not isinstance(child.tag, str):
                continue
            if ET.QName(child).localname == 'element':
                tag = child.get('ref') or ns + ':' + child.get('name')
                queue.append((ns, child, path + '/' + tag))
            else:
                queue.appendleft((ns, child, path))


# Independently chosen lexical pairs. Avoid inferring values from the reader.
EXAMPLES = {
    'bool': ('boolean ST_OnOff', 'false', '1'),
    'integer': ('int unsignedInt ST_DecimalNumber ST_PositiveCoordinate ST_Coordinate ST_Coordinate32 '
                'ST_PositiveCoordinate32 ST_AdjCoordinate ST_PositiveFixedAngle ST_FixedAngle ST_Angle '
                'ST_AdjAngle ST_TextMargin ST_TextFontSize ST_TwipsMeasure ST_SignedTwipsMeasure '
                'ST_DrawingElementId ST_LineWidth ST_TLTime ST_Index ST_TextPoint ST_TextNonNegativePoint',
                '240', '720'),
    'text': ('string ST_String ST_Xstring token ST_Name ST_TextTypeface', 'Oak & Ash', 'Café'),
    'language': ('ST_Lang', 'en-US', 'de-DE'),
    'hex': ('ST_LongHexNumber', '0000000A', '00123456'),
    'byte': ('ST_UcharHexNumber', '0A', '7F'),
    'color': ('ST_HexColor ST_HexColorRGB', '112233', 'FFEEDD'),
    'identifier': ('ST_XmlName ST_GeomGuideName', 'guideA', 'guideB'),
    'percent': ('ST_Percentage ST_PositiveFixedPercentage ST_FixedPercentage ST_PositivePercentage',
                '20%', '75%'),
    'number': ('double float', '1.25', '2.75'),
}


def examples(trees, ns, typ):
    prefix, _, local = typ.rpartition(':')
    for category, (names, first, second) in EXAMPLES.items():
        if local in names.split():
            return category, first, second
    tree = trees.get(prefix or ns)
    if tree is not None:
        enums = tree.findall(f'{{*}}simpleType[@name="{local}"]/{{*}}restriction/{{*}}enumeration')
        if len(enums) >= 2:
            return 'enum', enums[0].get('value'), enums[-1].get('value')
    return None


DATA = Path(__file__).with_suffix('.jsonl')


def type_validators(trees):
    # Compile just the simple types with libxml2. The fixtures isolate one
    # attribute, so sibling cardinality and full-document validity are out of scope.
    xsd = '{http://www.w3.org/2001/XMLSchema}'
    sources = {}
    for ns, tree in trees.items():
        model = ET.Element(xsd + 'schema', nsmap=tree.nsmap, targetNamespace=tree.get('targetNamespace'))
        for other, dep in trees.items():
            if ns != other:
                ET.SubElement(model, xsd + 'import', namespace=dep.get('targetNamespace'),
                              schemaLocation=other + '.xsd')
        for item in tree.findall(xsd + 'simpleType'):
            model.append(deepcopy(item))
            ET.SubElement(model, xsd + 'element', name=item.get('name'), type=item.get('name'))
        sources[ns + '.xsd'] = ET.tostring(model)

    class Resolver(ET.Resolver):
        def resolve(self, url, public_id, context):
            return self.resolve_string(sources[url], context)

    parser = ET.XMLParser(no_network=True, resolve_entities=False)
    parser.resolvers.add(Resolver())
    return ET.XMLSchema(ET.fromstring(sources['w.xsd'], parser, base_url='w.xsd'))


def refresh(cache):
    rows = []
    for edition in ['ecma1.zip', 'ecma4.zip']:
        trees = schemas(cache, edition)
        validator = type_validators(trees)
        for name in ROOTS:
            for ns, owner, path, key, typ in locations(trees, name):
                values = examples(trees, ns, typ)
                if not values:
                    continue
                prefix, _, local = typ.rpartition(':')
                if prefix != 'xsd':
                    node = ET.Element(ET.QName(trees[prefix or ns].get('targetNamespace'), local))
                    for value in values[1:]:
                        node.text = value
                        validator.assertValid(node)
                if owner == 'CT_TextCharBullet' and name == 'pptx':
                    continue  # The rendered marker already has an independent probe.
                feature = f'{edition}/{SCHEMAS[ns]}.xsd/{owner}/attribute:{key}'
                attr = 'w:' + key if ns == 'w' else key
                rows.append([name, feature, path, attr, *values])
    DATA.write_text(''.join(json.dumps(row, ensure_ascii=False) + '\n' for row in sorted(rows)))


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('cache', type=Path)
    refresh(parser.parse_args().cache)
