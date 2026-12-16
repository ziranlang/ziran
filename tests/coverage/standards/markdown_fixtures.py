#!/usr/bin/env python3
"""Reproduce official GFM examples from pinned upstream bytes, never a renderer."""
from html.parser import HTMLParser
from pathlib import Path
import hashlib
import json
import re

HERE = Path(__file__).with_name('formats')


class Examples(HTMLParser):
    def __init__(self):
        super().__init__()
        self.rows = []
        self.part = None
        self.section = ''
        self.heading = False
        self.title = []
        self.depth = 0

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if re.fullmatch('h[1-6]', tag):
            self.heading, self.title = True, []
        if tag == 'div' and attrs.get('class') == 'example':
            self.depth = 1
            self.rows.append(dict(example=int(attrs['id'].split('-')[1]), section=self.section))
        elif tag == 'div' and self.depth:
            self.depth += 1
        if self.depth and tag == 'code' and attrs.get('class') in ('language-markdown', 'language-html'):
            self.part = 'markdown' if attrs['class'] == 'language-markdown' else 'html'
            self.rows[-1][self.part] = ''

    def handle_endtag(self, tag):
        if tag == 'code':
            self.part = None
        if tag == 'div' and self.depth:
            self.depth -= 1
        if re.fullmatch('h[1-6]', tag):
            self.heading = False
            self.section = re.sub(r'^\s*[0-9.]+\s*', '', ''.join(self.title)).strip()

    def handle_data(self, text):
        if self.part:
            self.rows[-1][self.part] += text.replace('→', '\t')
        if self.heading:
            self.title.append(text)


def extract():
    parser = Examples()
    parser.feed((HERE / 'upstream/gfm-0.29-gfm.html').read_text())
    rows = parser.rows
    assert [r['example'] for r in rows] == list(range(1, 678))
    old = {}
    text = (HERE / 'upstream/gfm-0.29-gfm.txt').read_text()
    for match in re.finditer(r'^`{32} example([^\n]*)\n(.*?)^\.\n(.*?)^`{32}\s*$', text, re.M | re.S):
        old[match[2].replace('→', '\t'), match[3].replace('→', '\t')] = match[1].split()
    for row in rows:
        key = row['markdown'], row['html']
        if key in old:
            row['extensions'] = old[key]
            row['extension_source'] = 'cmark-gfm 0.29.0.gfm.0 example fence'
        else:
            row['extensions'] = {'Task list items (extension)': ['tasklist'],
                                 'Strikethrough (extension)': ['strikethrough'],
                                 'Autolinks (extension)': ['autolink']}.get(row['section'], [])
            row['extension_source'] = 'published 0.29-gfm section definition'
    return rows


def verify_pins():
    pins = json.loads((HERE / 'markdown-pins.json').read_text())
    root = Path(__file__).resolve().parents[3]
    for source in pins['files']:
        actual = hashlib.sha256((root / source['path']).read_bytes()).hexdigest()
        if actual != source['sha256']:
            raise ValueError(f'Markdown pinned bytes changed: {source["path"]}')
    if extract() != json.loads((HERE / 'gfm.json').read_text()):
        raise ValueError('GFM fixture does not reproduce the pinned official page')
    return pins


if __name__ == '__main__':
    verify_pins()
    print('Pinned CommonMark 652 / GFM 677 examples and upstream bytes verified')
