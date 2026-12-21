"""Pin complete WPT HTML and CSS trees independently of parser fixtures."""
from hashlib import sha256
import json
from pathlib import Path
from urllib.request import urlopen

HERE = Path(__file__).parent
pin = json.loads((HERE / 'sources.json').read_text())['wpt']


def tree(revision, recursive=False):
    url = f"https://api.github.com/repos/{pin['repo']}/git/trees/{revision}"
    with urlopen(url + ('?recursive=1' if recursive else ''), timeout=120) as response:
        data = json.load(response)
    if data['truncated']:
        raise ValueError(f'Truncated WPT directory {revision}')
    return data['tree']


root = {entry['path']: entry['sha'] for entry in tree(pin['revision'])}
report = dict(revision=pin['revision'], directories={})
for name in ('css', 'html'):
    files = sorted(f"{entry['sha']}  {name}/{entry['path']}\n"
                   for entry in tree(root[name], True) if entry['type'] == 'blob')
    paths = {line[42:].rstrip('\n') for line in files}
    if not {path for path in pin['files'] if path.startswith(name + '/')} <= paths:
        raise ValueError(f'Missing {name} parser inputs')
    report['directories'][name] = dict(tree=root[name], files=len(files),
        sha256=sha256(''.join(files).encode()).hexdigest())
    print(name, len(files))
(HERE / 'wpt-files.json').write_text(json.dumps(report, indent=2) + '\n')
