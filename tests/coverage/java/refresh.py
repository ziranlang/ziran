"""Regenerate the Java language inventory from the pinned JLS table of contents."""
import hashlib
from html.parser import HTMLParser
import json
from pathlib import Path
import re
import subprocess
from urllib.parse import urljoin
from urllib.request import urlopen

URL = 'https://docs.oracle.com/javase/specs/jls/se21/html/index.html'
SHA = '3090899388776c1a9d748564f65b557d49254318ee41054d4fab1283fae50e32'


class Contents(HTMLParser):
    def __init__(self):
        super().__init__()
        self.chapters = {}
        self.sections = {}
        self.href = None

    def handle_starttag(self, tag, attrs):
        if tag == 'a':
            self.href = dict(attrs).get('href')
            self.title = []

    def handle_data(self, data):
        if self.href:
            self.title.append(data)

    def handle_endtag(self, tag):
        if tag != 'a' or not self.href:
            return
        href, self.href = self.href, None
        match = re.fullmatch(r'jls-(\d+)\.html(?:#jls-(\d+(?:\.\d+)+))?', href)
        if not match:
            return
        chapter, section = match.groups()
        title = ' '.join(''.join(self.title).split())
        if not title.startswith((section or chapter) + '. '):
            return
        if section is None:
            self.chapters[chapter] = title
        elif 3 <= int(chapter) <= 18:
            if section in self.sections or not section.startswith(chapter + '.'):
                raise ValueError(f'Unexpected JLS section {section}')
            self.sections[section] = dict(id='section/' + section, name=title,
                                          category=self.chapters[chapter], url=urljoin(URL, href))


def public_api(inventory):
    data = subprocess.check_output(['java', '-Xmx384m', '--add-modules', 'ALL-SYSTEM',
                                    str(Path(__file__).with_name('PublicApi.java'))])
    url = 'https://docs.oracle.com/en/java/javase/21/docs/api/'
    inventory['sources'].append(dict(name='OpenJDK exported API signatures',
        version='21.0.13.1+2-1-deb13u1-Debian', url=url, sha256=hashlib.sha256(data).hexdigest(),
        license='GPL-2.0 with Classpath Exception'))
    for line in data.decode().splitlines():
        module, owner, member = line.split('\t')
        name = owner.replace('$', '.') + ('.' + member.replace('$', '.') if member else '')
        inventory['features'].append(dict(id='jdk/' + name, name=name, category='JDK ' + module,
            url=url + module + '/' + owner.replace('.', '/').replace('$', '.') + '.html'))


def main():
    with urlopen(URL, timeout=45) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != SHA:
        raise ValueError('Java SE 21 contents changed. Review the inventory before updating its digest.')
    index = Contents()
    index.feed(data.decode('utf-8'))
    parents = {number.rsplit('.', 1)[0] for number in index.sections}
    leaves = [item for number, item in index.sections.items() if number not in parents]
    if len(leaves) < 400 or len({item['category'] for item in leaves}) != 16:
        raise ValueError('Incomplete Java SE 21 contents')
    excluded = [dict(id=f'chapter/{n}', name=index.chapters[str(n)], category='Scope',
                     url=urljoin(URL, f'jls-{n}.html'), reason=reason)
                for n, reason in [(1, 'Introduction and notation'), (2, 'Grammar notation'),
                                  (19, 'Collected grammar repeats the language chapters')]]
    inventory = {'$schema': '../inventory.schema.json', 'suite': 'java',
                 'sources': [dict(name='The Java Language Specification', version='Java SE 21',
                                  url=URL, sha256=SHA, license='Oracle JLS section titles and identifiers')],
                 'features': leaves, 'excluded': excluded}
    public_api(inventory)
    Path(__file__).with_name('inventory.json').write_text(json.dumps(inventory, indent=2, ensure_ascii=False) + '\n')
    print(f'Java SE 21 · {len(leaves)} sections and API entries')


if __name__ == '__main__':
    main()
