"""Add published grammar, specification and schema declarations to behavior fixtures."""
from hashlib import sha256
import io
import json
from pathlib import Path
import re
import sys
from urllib.request import urlopen
import zipfile

from lxml import etree, html
import formats
import office


def publication(key):
    pin = office.SOURCES[key]
    cached = Path(sys.argv[1]) / key if len(sys.argv) > 1 else None
    data = cached.read_bytes() if cached and cached.is_file() else urlopen(pin['url'], timeout=120).read()
    if sha256(data).hexdigest() != pin['sha256']:
        raise ValueError(f'Changed publication {key}')
    return data


def schema(data):
    # Distinguish identically named local attributes in separate parent declarations.
    root = etree.fromstring(data, etree.XMLParser(resolve_entities=False, no_network=True))
    for node in root.xpath('//*[@name]'):
        kind = etree.QName(node).localname
        if kind in {'ref', 'param'}:
            continue
        parts = [parent.get('name') for parent in node.iterancestors() if parent.get('name')]
        yield '/'.join([*reversed(parts), kind + ':' + node.get('name')])


def spreadsheets(name):
    for key in office.OFFICE[name]:
        if key.endswith('.html'):
            continue
        raw = publication(key)
        if not key.endswith('.zip'):
            yield key, key, raw
            continue
        with zipfile.ZipFile(io.BytesIO(raw)) as package:
            member, = [m for m in package.namelist() if 'XMLSchema' in m]
            with zipfile.ZipFile(io.BytesIO(package.read(member))) as archive:
                for file in sorted(archive.namelist()):
                    # SpreadsheetML plus shared packages, relationships and drawings.
                    if file.endswith('.xsd') and not file.startswith(('wml', 'pml')):
                        yield key, key + '/' + file, archive.read(file)


def refresh(name):
    if name == 'yaml':
        formats.yaml_cases.refresh()
    suite, _ = formats.report(name, formats.fixtures(name), [], expand=False)
    features = [{k: v for k, v in f.items() if k not in ('status', 'cases')} for f in suite['features']]
    for n, item in enumerate(suite['excluded']):
        item.update(id=f'dialect/{n}', category='Outside standard')

    def add(category, label, url):
        features.append(dict(id=f'{category}/{label}', name=label, category=category, url=url))

    if name == 'yaml':
        if not features:
            raise ValueError('Missing safe_load comparisons')
    elif name == 'compression':
        for pin in suite['sources'][1:]:
            if sha256(urlopen(pin['url'], timeout=60).read()).hexdigest() != pin['sha256']:
                raise ValueError(f"Changed publication {pin['name']}")
    elif name in office.SPREADSHEETS:
        for key, label, raw in spreadsheets(name):
            for declaration in sorted(set(schema(raw))):
                add(label, declaration, office.SOURCES[key]['url'])
    elif name in ('csv', 'tsv'):
        comparisons = [f for f in features if f['category'] not in ('Import', 'Export')]
        features = [f for f in features if f['category'] in ('Import', 'Export')]
        start = len(features)
        raw = publication(office.OFFICE[name][0]).decode()
        for rule in re.findall(r'^\s*([\w-]+)\s+(?:::)?= ', raw, re.M):
            add('Grammar', rule, office.reference(name))
        if name == 'csv':
            for rule in re.findall(r'^   ([1-7])\.  ', raw, re.M):
                add('Record rules', 'RFC 4180 §2.' + rule, office.reference(name))
        for label in ('charset', 'header') if name == 'csv' else ('Character Set', 'Encoding Type'):
            add('Media type', label, office.reference(name))
        if features[start:] != comparisons:
            raise ValueError(f'{name}: published declarations and executable comparisons differ')
    else:
        if name == 'commonmark':
            url = 'https://spec.commonmark.org/0.31.2/'
            raw = urlopen(url, timeout=60).read()
            if sha256(raw).hexdigest() != 'c85f56cc2101f761cc94215c677cd2c7c1ecca9c47be016479fdfe718af60f0d':
                raise ValueError('Changed CommonMark specification')
            suite['sources'].append(dict(name='CommonMark specification headings', version='0.31.2',
                url=url, sha256=sha256(raw).hexdigest(), license='CC BY-SA 4.0'))
        else:
            url = formats.GFM
            raw = (formats.HERE / 'upstream/gfm-0.29-gfm.html').read_bytes()
        for heading in html.fromstring(raw).xpath('//*[self::h1 or self::h2 or self::h3 or self::h4][@id]'):
            add('Specification sections', heading.get('id'), url + '#' + heading.get('id'))
    if (name not in ('compression', 'yaml', 'csv', 'tsv') and len(features) <= len(suite['features'])) or len({f['id'] for f in features}) != len(features):
        raise ValueError(f'{name}: missing or duplicate declarations')
    inventory = {'$schema': '../inventory.schema.json', 'suite': name, 'sources': suite['sources'],
                 'features': features, 'excluded': suite['excluded']}
    path = formats.HERE.parent.parent / name / 'inventory.json'
    path.parent.mkdir(exist_ok=True)
    path.write_text(json.dumps(inventory, indent=2, ensure_ascii=False) + '\n')
    print(name, len(features))


if __name__ == '__main__':
    for suite_name in formats.SUITES:
        refresh(suite_name)
