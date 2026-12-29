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


def package(name, version):
    metadata = json.loads(fetch('https://registry.npmjs.org/' + name.replace('/', '%2f') + '/' + version))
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
    metadata, archive, digest = package('@webref/css', '8.8.2')
    data = json.load(archive.extractfile('package/css.json'))
    features, excluded = [], []
    for category in ('properties', 'selectors', 'atrules', 'functions', 'types'):
        for item in data[category]:
            scope = ','.join(item.get('for', []))
            feature = {'id': category + '/' + item['name'] + (' for ' + scope if scope else ''),
                       'category': category, 'name': item['name'], 'url': item['href']}
            if 'syntax' in item:
                feature['syntax'] = item['syntax']
            features.append(feature)
            for descriptor in item.get('descriptors', []):
                features.append({'id': 'descriptors/' + item['name'] + '/' + descriptor['name'],
                                 'category': 'descriptors', 'name': descriptor['name'],
                                 'url': descriptor['href'], **({'syntax': descriptor['syntax']} if 'syntax' in descriptor else {})})
    snapshot('css', [{'name': '@webref/css', 'version': metadata['version'],
                     'url': metadata['dist']['tarball'], 'sha256': digest,
                     'license': 'MIT', 'definitions': f"https://cdn.jsdelivr.net/npm/@webref/css@{metadata['version']}/css.json"}], features, excluded)


# WHATWG commit snapshots contain the entire standard in one document.
HTML_COMMIT = '1c556c5897b7448c6dd1b9adc20305547168499a'
HTML_DIGEST = '1cbdd94af168d67e5156c2c4ca5e2634c8b8d558e9c73f054d7b92f14a989483'


class HtmlApi(HTMLParser):
    """Read Web IDL definition anchors directly from the frozen specification."""
    def __init__(self, add):
        super().__init__()
        self.add = add
        self.current = None

    def handle_starttag(self, tag, attrs):
        if tag != 'dfn':
            return
        attrs = dict(attrs)
        kind = attrs.get('data-dfn-type')
        if kind in {'attribute', 'method', 'interface', 'constructor', 'const', 'dict-member',
                    'dictionary', 'enum', 'enum-value', 'callback', 'typedef', 'event'} and attrs.get('id'):
            self.current = (attrs, [])

    def handle_data(self, data):
        if self.current:
            self.current[1].append(data)

    def handle_endtag(self, tag):
        if tag == 'dfn' and self.current:
            attrs, text = self.current
            self.current = None
            name = ' '.join(''.join(text).split()) or attrs['id']
            owner = attrs.get('data-dfn-for')
            self.add('DOM ' + attrs['data-dfn-type'], (owner + '.' if owner else '') + name,
                     '#' + attrs['id'])


def refresh_html():
    url = f'https://html.spec.whatwg.org/commit-snapshots/{HTML_COMMIT}/'
    raw = fetch(url)
    if hashlib.sha256(raw).hexdigest() != HTML_DIGEST:
        raise ValueError('Unexpected HTML snapshot digest')
    document = raw.decode()
    date = re.search(r'<span class=pubdate>([^<]+)</span>', document)[1]
    # Informational sections have no API to call. Keep the document parsing
    # fixtures tied to the exact paragraphs independently serialized in prose.json.
    for case in json.loads((ROOT / 'html/prose.json').read_text()):
        if case['input'] not in document or 'id=' + case['feature'].split('#')[1] not in case['input']:
            raise ValueError('Review changed HTML prose sample: ' + case['feature'])
    index = Index()
    index.feed(document[document.index('<h3 id=elements-3 '):document.index('<h3 id=element-interfaces ')])
    features = {}
    def add(category, name, target):
        feature = {'id': category + '/' + name, 'category': category, 'name': name,
                   'url': urljoin(url, target)}
        features[feature['id']] = feature
    HtmlApi(add).feed(document)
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
    # Stable feature IDs retain WHATWG multipage filenames. The snapshot
    # supplies all headings and destinations, including named characters.
    chapters = json.loads((ROOT / 'html/chapters.json').read_text())
    toc = Index()
    toc.feed(document[document.index('<h2 id=contents '):document.index('<h2 id=introduction>')])
    chapter = None
    for target, title in toc.links:
        anchor = target.removeprefix('#')
        if anchor == 'obsolete':
            chapter = 'obsolete.html'
        if anchor == 'index':
            chapter = None
        if anchor in chapters:
            chapter = chapters[anchor]
        if chapter and re.match(r'^#[a-z0-9_(-]', target):
            add('sections', chapter + target, target)
    fake = features.pop('DOM interface/FakeWorkletGlobalScope')
    fake['reason'] = 'Made up for the examples of worklets; no browser has it'
    snapshot('html', [{
        'name': 'WHATWG HTML Living Standard, full commit snapshot',
        'version': f'{date} / {HTML_COMMIT[:12]}',
        'url': url, 'sha256': HTML_DIGEST, 'license': 'CC-BY-4.0'
    }], list(features.values()), [fake])


if __name__ == '__main__':
    refresh_html()
    refresh_css()
