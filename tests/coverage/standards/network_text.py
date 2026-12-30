"""Collect independent saved measurements for the Networking and Text cards."""
from datetime import datetime, timezone
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[3]
LANGS = dict(c99='main.c', ts='main.ts', js='main.js', java='Main.java', lua='main.lua', python='main.py')
LIB = 'examples/module-libraries'
COVER = 'tests/coverage'
MODULES = ['ip/wire', 'tcpip/tcpip', 'websocket/websocket', 'text/casing', 'text/utf8',
           'text/pattern', 'text/html_format', 'terminal/engine', 'i18n/i18n']
UNICODE = {'NormalizationTest': 400680, 'CaseFolding CF': 1585, 'CaseFolding CS': 1512,
           'CaseFolding T': 2, 'GraphemeBreakTest': 766, 'WordBreakTest': 1944,
           'SentenceBreakTest': 512, 'LineBreakTest': 19338, 'BidiTest': 770241,
           'BidiCharacterTest': 91707}
WIRE = 'dns mdns doh answer mqtt ntp stun turn sftp ssh smtp imap pop3'.split()
WEB = 'h1 h2 h3 reject reject cookie cache redirect proxy local sse ws'.split()


def run(*args):
    result = subprocess.run(args, cwd=ROOT, text=True, stdout=subprocess.PIPE)
    print(result.stdout, flush=True)
    result.check_returncode()
    return result.stdout


def digest(path):
    return sha256((ROOT / path).read_bytes()).hexdigest()


def inputs():
    files = [Path(__file__).relative_to(ROOT), Path(LIB, 'verify.py'), Path(LIB, 'websocket-peer.py')]
    for entry in [f'{COVER}/unicode-checks', f'{COVER}/international-hosts', f'{COVER}/web-protocols', 'examples/core/unicode',
                  *(f'{LIB}/entries/{m.replace("/", "_")}' for m in MODULES)]:
        files.extend(f.relative_to(ROOT) for f in (ROOT / entry).iterdir() if f.is_file())
    return {str(f): digest(f) for f in sorted(files)}


def collect(tmp):
    before = inputs()
    data = {'inputs': before}
    for name in ('text', 'tcpip', 'ip', 'http', 'websocket', 'terminal', 'i18n', 'python-urllib'):
        path = 'modules/' + name
        if run('git', '-C', path, 'status', '--porcelain', '--untracked-files=normal').strip():
            raise ValueError('Commit measured sources first: ' + name)
        data.setdefault('modules', {})[name] = run('git', '-C', path, 'rev-parse', 'HEAD').strip()
    for name in ['text/tests/buffers', 'text/tests/standards', 'ip/tests/wire']:
        run('tests/standalone-cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-pedantic', 'modules/' + name + '.c', '-o', tmp / 'check')
        run(tmp / 'check')
    unicode = run('python3', f'{COVER}/unicode-checks/run.py')
    scores = re.findall(r'^(.+?) +(\d+)\s*/\s*(\d+)$', unicode, re.M)
    if {key: int(p) for key, p, total in scores if p == total} != UNICODE or len(scores) != len(UNICODE):
        raise ValueError('Unexpected Unicode 17 vector counts')
    data['unicode'] = UNICODE
    host = run('python3', f'{COVER}/international-hosts/check.py')
    if 'strict IDNA: 12530/12530' not in host or 'RFC 3986 resolution: 48/48;' not in host:
        raise ValueError('Missing international host results')
    run('./ziran', 'run', f'{COVER}/international-hosts/consumer.py')
    data['hosts'] = {'IDNA': 12530, 'RFC 3986': 48, 'Python': 1}
    peer = run('make', '-s', '-C', 'modules/tcpip', 'test', 'interop')
    data['peer'] = re.findall('^PASS (.+)$', peer, re.M)
    if len(data['peer']) != 6 or not all(x in peer for x in ('AF_INET ', 'AF_INET6', 'reordered', 'DHCP', 'neighbor', 'checksums')):
        raise ValueError('Missing packet results')
    web = run('uv', 'run', f'{COVER}/web-protocols/run.py')
    data['web'] = re.findall('^PASS (\\w+) ', web, re.M)
    if data['web'] != WEB:
        raise ValueError('Missing web scenarios')
    for lang, file in LANGS.items():
        if run('./ziran', 'run', 'examples/core/unicode/' + file).splitlines() != ['strasse', 'Å', '2', '1']:
            raise ValueError('Unexpected Unicode result in ' + lang)
    run('python3', LIB + '/verify.py', '--output', tmp, *(arg for m in MODULES for arg in ('--module', m)))
    cells = json.loads((tmp / 'results.json').read_text())
    expected = {(module, lang) for module in MODULES for lang in LANGS}
    for cell in cells:
        module, lang = cell['module'], cell['language']
        expected.remove((module, lang))
        if cell['status'] != 'passed' or cell['exit_code'] or any(digest(p) != h for p, h in cell['inputs'].items()):
            raise ValueError('Failed or changed example ' + module)
        if module == 'ip/wire':
            source = (ROOT / cell['source']).read_text()
            for method in WIRE:
                if not re.search(r'(?:\.' + method + r'\(|"' + method + r'",)', source):
                    raise ValueError('Missing method ' + method)
    if expected or inputs() != before:
        raise ValueError('Incomplete or changed example inputs')
    for name, revision in data['modules'].items():
        if run('git', '-C', 'modules/' + name, 'rev-parse', 'HEAD').strip() != revision:
            raise ValueError('Module changed during measurement')
    data['engines'] = {key: sorted({cell[key] for cell in cells}) for key in ('compiler_sha256', 'runner_sha256')}
    data['examples'] = {name: list(LANGS) for name in MODULES + ['text/standards']}
    data['wire'] = WIRE
    data['utc'] = datetime.now(timezone.utc).isoformat(timespec='seconds')
    return data


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as folder:
        result = collect(Path(folder))
        (ROOT / 'website/site/assets/network-text.json').write_text(json.dumps(result, indent=2) + '\n')
