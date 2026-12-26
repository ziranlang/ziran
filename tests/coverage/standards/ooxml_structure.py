"""Rebuild Word and presentation placement checks from pinned ECMA-376 archives.

Use ooxml_structure.py CACHE, where CACHE contains ecma1.zip and ecma4.zip.
XMLSchema must accept the complete part and reject both mutations before a
placement case is recorded. No prose, rendering or whole-package credit.
"""
import gzip
from hashlib import sha256
import io
import json
from pathlib import Path
import sys
import tempfile
import zipfile

import office
import spreadsheet_xsd as xsd

HERE = Path(__file__).resolve().parent
HEADER = HERE.parents[2] / 'src/documents/ooxml_fields.h'
DATA = HERE / 'ooxml_placements.jsonl.gz'
COMMON = {'dml-main': {'theme', 'themeManager', 'themeOverride', 'tblStyleLst'},
          'dml-chart': {'chartSpace', 'userShapes'},
          'dml-diagram': {'dataModel', 'colorsDef', 'styleDef', 'layoutDef'},
          'shared-documentPropertiesExtended': None, 'shared-documentPropertiesCustom': None,
          'shared-customXmlDataProperties': None, 'shared-additionalCharacteristics': None}
PROFILES = {'docx': {**COMMON, 'wml': None, 'shared-bibliography': None},
            'pptx': {**COMMON, 'pml': None}}
DEPENDENCIES = ('dml-chartDrawing', 'shared-commonSimpleTypes', 'shared-relationshipReference',
                'shared-documentPropertiesVariantTypes', 'shared-customXmlSchemaProperties',
                'shared-math', 'dml-picture', 'dml-wordprocessingDrawing', 'xml')
XML = 'http://www.w3.org/XML/1998/namespace'


def unpack(cache, edition, folder):
    archive = cache / edition
    if sha256(archive.read_bytes()).hexdigest() != office.SOURCES[edition]['sha256']:
        raise ValueError(edition)
    with zipfile.ZipFile(archive) as outer:
        member, = [m for m in outer.namelist() if 'XMLSchema' in m]
        with zipfile.ZipFile(io.BytesIO(outer.read(member))) as inner:
            for filename in inner.namelist():
                if not filename.endswith('.xsd'):
                    continue
                raw = inner.read(filename)
                if edition == 'ecma1.zip' and filename == 'wml.xsd':
                    # Part 1 uses the Transitional spelling for three Strict
                    # boolean defaults. Keep the defaults and all content models.
                    assert raw.count(b'default="off"') == 3
                    raw = raw.replace(b'default="off"', b'default="false"')
                if filename in ('wml.xsd', 'shared-math.xsd'):
                    # Both import the reserved namespace without a location. Only
                    # xml:space is referenced. Supply its XML 1.0 definition offline.
                    raw = raw.replace(f'namespace="{XML}"/>'.encode(),
                                      f'namespace="{XML}" schemaLocation="xml.xsd"/>'.encode())
                (folder / Path(filename).name).write_bytes(raw)
    (folder / 'xml.xsd').write_text(f'''<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema" targetNamespace="{XML}">
      <xs:attribute name="space"><xs:simpleType><xs:restriction base="xs:NCName">
        <xs:enumeration value="preserve"/><xs:enumeration value="default"/>
      </xs:restriction></xs:simpleType></xs:attribute></xs:schema>''')


class DocumentSchema(xsd.Schema):
    def tag(self, node):
        if node.get('ref'):
            prefix, _, local = node.get('ref').rpartition(':')
            return (XML, local) if prefix == 'xml' else super().tag(node)
        tree = node.getroottree().getroot()
        if xsd.kind(node) == 'attribute' and tree.get('attributeFormDefault') == 'qualified':
            return self.ns[tree], node.get('name')
        return super().tag(node)

    def value(self, node, typ):
        local = (typ or '').split(':')[-1]
        special = {'ST_SlideId': '256', 'ST_SlideMasterId': '2147483648',
                   'ST_SlideLayoutId': '2147483649', 'ST_DateTime': '2001-01-01T00:00:00Z',
                   'ST_LongHexNumber': '12345678', 'ST_ShortHexNumber': '1234',
                   'ST_UcharHexNumber': '12', 'ST_HexColor': '112233', 'ST_OnOff': 'true',
                   'ST_Lang': 'en-US', 'ST_XmlName': 'Field', 'ST_TwipsMeasure': '120',
                   'ST_String': 'Sample', 'ST_SignedTwipsMeasure': '120'}
        if local in special:
            return special[local]
        return super().value(node, typ)


def refresh(cache):
    models, rows = [], {}
    for edition in ('ecma1.zip', 'ecma4.zip'):
        with tempfile.TemporaryDirectory() as temp:
            folder = Path(temp)
            unpack(cache, edition, folder)
            for name, parts in PROFILES.items():
                schema = DocumentSchema(folder, parts, DEPENDENCIES)
                for row in schema.witnesses(edition):
                    rows.setdefault((name, row[0]), row)
                print(name, edition, sum(k[0] == name for k in rows), flush=True)
                del schema
            models.append(DocumentSchema(folder, PROFILES['docx'] | PROFILES['pptx'], DEPENDENCIES, validate=False))
    xsd.table(models, HEADER, 'ooxml_structure.py')
    with gzip.GzipFile(DATA, 'wb', mtime=0) as out:
        for name, feature in sorted(rows):
            out.write((json.dumps([name, *rows[name, feature]], separators=(',', ':')) + '\n').encode())


if __name__ == '__main__':
    refresh(Path(sys.argv[1]))
