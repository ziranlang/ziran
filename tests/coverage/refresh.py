#!/usr/bin/env python3
"""Refresh the opt-in standards inventory from current primary sources."""
import base64
import hashlib
import io
import json
from pathlib import Path
import re
import tarfile
from html.parser import HTMLParser
from urllib.parse import urljoin
from urllib.request import urlopen

ROOT = Path(__file__).resolve().parent


def fetch(url):
    with urlopen(url, timeout=60) as response:
        return response.read()


def package(name):
    metadata = json.loads(fetch('https://registry.npmjs.org/' + name.replace('/', '%2f') + '/latest'))
    raw = fetch(metadata['dist']['tarball'])
    algorithm, expected = metadata['dist']['integrity'].split('-', 1)
    if base64.b64encode(hashlib.new(algorithm, raw).digest()).decode() != expected:
        raise ValueError('Registry archive integrity mismatch: ' + name)
    archive = tarfile.open(fileobj=io.BytesIO(raw), mode='r:gz')
    return metadata, archive, hashlib.sha256(raw).hexdigest()


class Index(HTMLParser):
    """Read index tables, including their intentionally omitted cell end tags."""
    def __init__(self):
        super().__init__()
        self.tables = []
        self.table = self.row = self.cell = None
        self.link = None
        self.links = []

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == 'a':
            self.link = [attrs.get('href', ''), '']
        if tag == 'table':
            self.table = {'id': attrs.get('id', ''), 'rows': []}
            self.tables.append(self.table)
        elif tag == 'tr' and self.table is not None:
            self.row = []
            self.table['rows'].append(self.row)
            self.cell = None
        elif tag in ('td', 'th') and self.row is not None:
            self.cell = {'text': '', 'links': []}
            self.row.append(self.cell)

    def handle_endtag(self, tag):
        if tag == 'a' and self.link:
            self.links.append(self.link)
            if self.cell is not None:
                self.cell['links'].append(self.link)
            self.link = None
        elif tag == 'table':
            self.table = self.row = self.cell = None
        elif tag in ('td', 'th'):
            self.cell = None
        elif tag == 'tr':
            self.row = self.cell = None

    def handle_data(self, data):
        if self.cell is not None:
            self.cell['text'] += data
        if self.link is not None:
            self.link[1] += data


def snapshot(suite, sources, features, excluded):
    features.sort(key=lambda feature: feature['id'])
    ids = [feature['id'] for feature in features]
    if len(ids) != len(set(ids)) or not features:
        raise ValueError('Empty or duplicate feature inventory: ' + suite)
    document = {'$schema': '../inventory.schema.json', 'suite': suite,
                'sources': sources, 'features': features, 'excluded': excluded}
    target = ROOT / suite / 'inventory.json'
    target.write_text(json.dumps(document, ensure_ascii=False, indent=2) + '\n')
    print(suite + ': ' + str(len(features)) + ' features; ' + str(len(excluded)) + ' explicit exclusions')


def refresh_css():
    metadata, archive, digest = package('@webref/css')
    data = json.load(archive.extractfile('package/css.json'))
    features, excluded = [], []
    # Superseded authoring features still listed for browser compatibility.
    obsolete = {'clip': 'clip-path', 'page-break-before': 'break-before',
                'page-break-after': 'break-after', 'page-break-inside': 'break-inside'}
    for category in ('properties', 'selectors', 'atrules', 'functions', 'types'):
        for item in data[category]:
            scope = ','.join(item.get('for', []))
            feature = {'id': category + '/' + item['name'] + (' for ' + scope if scope else ''),
                       'category': category, 'name': item['name'], 'url': item['href']}
            reason = None
            if item['name'].lstrip('@:<').startswith('-') or 'compat.spec.whatwg.org' in item['href']:
                reason = 'Vendor or compatibility feature'
            elif item.get('legacyAliasOf'):
                reason = 'Legacy alias of ' + item['legacyAliasOf']
            elif category == 'properties' and item['name'] in obsolete:
                reason = 'Superseded by ' + obsolete[item['name']]
            if reason:
                excluded.append({**feature, 'reason': reason})
                continue
            if 'syntax' in item:
                feature['syntax'] = item['syntax']
            features.append(feature)
            for descriptor in item.get('descriptors', []):
                features.append({'id': 'descriptors/' + item['name'] + '/' + descriptor['name'],
                                 'category': 'descriptors', 'name': descriptor['name'],
                                 'url': descriptor['href'], **({'syntax': descriptor['syntax']} if 'syntax' in descriptor else {})})
    snapshot('css', [{'name': '@webref/css', 'version': metadata['version'],
                     'url': metadata['dist']['tarball'], 'sha256': digest,
                     'license': 'MIT', 'definitions': 'https://github.com/w3c/webref/tree/main/packages/css'}], features, excluded)


def refresh_html():
    url = 'https://html.spec.whatwg.org/multipage/indices.html'
    raw = fetch(url)
    index = Index()
    index.feed(raw.decode())
    features = {}
    def add(category, name, target):
        feature = {'id': category + '/' + name, 'category': category, 'name': name,
                   'url': urljoin(url, target)}
        features[feature['id']] = feature
    # The WHATWG index explicitly lists conforming elements and features only.
    for row in index.tables[0]['rows'][1:]:
        if not row:
            continue
        for target, name in row[0]['links']:
            if re.fullmatch('[a-z][a-z0-9]*', name):
                add('elements', name, target)
    for table in index.tables:
        category = {'attributes-1': 'attributes', 'ix-event-handlers': 'handlers'}.get(table['id'])
        if not category:
            continue
        for row in table['rows'][1:]:
            if len(row) < 2:
                continue
            name = row[0]['text'].strip()
            if not re.fullmatch('[a-z][a-z0-9-]*', name):
                continue
            for target, element in row[1]['links']:
                add(category, element.strip() + '/' + name, target)
            if not row[1]['links']:
                add(category, 'global/' + name, '#attributes-3')
    # Keep the entire current specification's section index visible: elements
    # alone omit parsing, forms, navigation, storage, workers and web APIs.
    toc_url = 'https://html.spec.whatwg.org/multipage/'
    toc_raw = fetch(toc_url)
    toc = Index()
    toc.feed(toc_raw.decode())
    excluded = []
    for target, title in toc.links:
        if not re.match(r'^[a-z0-9-]+\.html#[a-z0-9_(-]', target):
            continue
        if target.startswith(('obsolete.html', 'references.html', 'indices.html')):
            continue
        add('sections', target, target)
    version = re.search(r'Last Updated ([^<\n]+)', raw.decode())
    entities_url = 'https://html.spec.whatwg.org/entities.json'
    entities = fetch(entities_url)
    snapshot('html', [
        {'name': 'WHATWG HTML Living Standard conforming index', 'version': version[1].strip() if version else 'Living Standard',
         'url': url, 'sha256': hashlib.sha256(raw).hexdigest(), 'license': 'CC-BY-4.0'},
        {'name': 'WHATWG HTML Living Standard contents', 'version': 'Living Standard',
         'url': toc_url, 'sha256': hashlib.sha256(toc_raw).hexdigest(), 'license': 'CC-BY-4.0'},
        {'name': 'WHATWG HTML named character references', 'version': 'Living Standard',
         'url': entities_url, 'sha256': hashlib.sha256(entities).hexdigest(), 'license': 'CC-BY-4.0'}
    ], list(features.values()), excluded)


if __name__ == '__main__':
    refresh_html()
    refresh_css()
