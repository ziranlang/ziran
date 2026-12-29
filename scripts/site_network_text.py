"""Render independently measured protocol, Unicode and frontend evidence."""
import hashlib
from html import escape
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
ASSET = ROOT / 'site/assets/network-text.json'
GROUPS = {'networking': ('wire', 'web-protocols', 'network-peers', 'international-hosts'), 'text': ('unicode', 'text-operations')}
INFO = {
    'international-hosts': ('IDNA and URI resolution', 'Unicode', 'https://www.unicode.org/Public/idna/15.1.0/', 'Unicode 15.1 and RFC 3986',
                            'Strict nontransitional UTS #46 checks apply DNS length constraints in both directions. Native tests also check URL boundaries. The Python example exercises the ZX bindings.'),
    'wire': ('Internet messages', 'IETF', 'https://www.rfc-editor.org/rfc/rfc1035', 'Message codecs · six languages',
             'These examples compare bytes and decoded values. Session negotiation, live mail delivery, authenticated SSH and SFTP transfers, MQTT broker sessions, ICE and WebRTC are outside this measurement.'),
    'network-peers': ('TCP/IP interoperability', 'IETF', 'https://www.rfc-editor.org/rfc/rfc9293', 'Linux peers and packet fixtures',
                      'Linux kernel sockets exchange traffic with lwIP in a private network namespace. Ethernet discovery uses local frames. Tests cover selected exchanges on Linux only.'),
    'web-protocols': ('HTTP, TLS and WebSocket', 'IETF', 'https://www.rfc-editor.org/rfc/rfc9110', 'Local servers · native Linux',
                      'The Linux transport uses libcurl with Hypercorn, aioquic and WebSocket peers. These scenarios cover selected transactions. They do not certify complete HTTP or TLS implementations.'),
    'unicode': ('Unicode 17', 'Unicode', 'https://www.unicode.org/Public/17.0.0/ucd/', 'Official vectors · native C99',
                'Each row counts test evaluations. Normalization tests four forms against five inputs per record. Bidirectional tests include the paragraph directions specified by each vector. Font shaping, locale collation and transliteration are outside these counts.'),
    'text-operations': ('Text operations', 'Ziran', 'https://git.waozi.xyz/ziran/text', 'Examples · six languages',
                        'Each example checks selected outputs in each language on the Linux ZX interpreter. The Unicode example checks four outputs. The full Unicode vector suite runs separately in native C99.'),
}
WIRE = dict(dns='DNS A query · RFC 1035', mdns='mDNS and DNS-SD PTR query · RFC 6762 / 6763',
            doh='DNS over HTTPS GET parameter · RFC 8484', answer='DNS compressed A answer · RFC 1035',
            mqtt='MQTT 3.1.1 retained QoS 0 PUBLISH', ntp='NTPv4 request · RFC 5905',
            stun='STUN Binding request · RFC 8489', turn='TURN Allocate request · RFC 8656',
            sftp='SFTP v3 INIT', ssh='SSH identification · RFC 4253', smtp='SMTP EHLO · RFC 5321',
            imap='IMAP CAPABILITY · RFC 9051', pop3='POP3 USER · RFC 1939')
WEB = [('h1', 'HTTP/1.1'), ('h2', 'HTTP/2 over TLS with ALPN'), ('h3', 'HTTP/3 over QUIC'),
       ('reject', 'Reject an untrusted certificate'), ('reject', 'Reject a hostname mismatch'),
       ('cookie', 'Cookie isolation'), ('cache', 'ETag validation and 304'), ('redirect', 'Redirect disabled'),
       ('proxy', 'Absolute request target through HTTP proxy'), ('local', 'Bypass proxy on loopback'),
       ('sse', 'Server-sent events across byte boundaries'), ('ws', 'WebSocket text, binary and close 1000')]
TEXT = {'text/standards': 'Unicode folding, composition, grapheme boundary and visual order',
        'text/casing': 'Greek, Turkish and Lithuanian casing', 'text/utf8': 'UTF-8 and terminal width',
        'text/pattern': 'Pattern captures, backreferences and errors', 'text/html_format': 'HTML fragment and character references',
        'terminal/engine': 'ANSI screen controls and resizing', 'i18n/i18n': 'English and Spanish message selection'}
LANGS = {'c99', 'ts', 'js', 'java', 'lua', 'python'}
ZX = 'C99, TypeScript, JavaScript, Java, Lua and Python · Linux ZX'
NATIVE = 'Native C99 · Linux'


def rows(data):
    if data['web'] != [mode for mode, _ in WEB] or data['wire'] != list(WIRE):
        raise ValueError('Protocol evidence does not match the published inventory')
    if set(data['examples']) != {*TEXT, 'tcpip/tcpip', 'websocket/websocket', 'ip/wire'} or any(
            len(langs) != 6 or set(langs) != LANGS for langs in data['examples'].values()):
        raise ValueError('Incomplete language evidence')
    if len(data['peer']) != 6 or len(data['unicode']) != 10 or any(type(n) != int or n <= 0 for n in data['unicode'].values()):
        raise ValueError('Incomplete native evidence')
    if data['hosts'] != {'IDNA': 12530, 'RFC 3986': 48, 'Python': 1}:
        raise ValueError('Incomplete host evidence')
    return {'international-hosts': [('IDNA to ASCII and Unicode', NATIVE, data['hosts']['IDNA']),
                                    ('RFC 3986 reference resolution', NATIVE, data['hosts']['RFC 3986']),
                                    ('International host example', 'Python · Linux ZX', 1)],
            'wire': [(label, ZX, 6) for label in WIRE.values()],
            'web-protocols': [(label, NATIVE, 1) for _, label in WEB] + [('WebSocket local echo example', ZX, 6)],
            'network-peers': [(label, NATIVE, 1) for label in data['peer']] + [('IPv6 UDP and IPv4 TCP loopback example', ZX, 6)],
            'unicode': [(label, NATIVE, n) for label, n in data['unicode'].items()],
            'text-operations': [(label, ZX, 6) for label in TEXT.values()] + [('UTF-8, UTF-16, UTF-32 and wide buffers including invalid input', NATIVE, 1)]}


def freshness(data):
    for path, digest in data['inputs'].items():
        source = ROOT / path
        if not source.is_file() or hashlib.sha256(source.read_bytes()).hexdigest() != digest:
            return 'Saved run · test inputs changed'
    pins = subprocess.check_output(['git', 'ls-tree', 'HEAD', 'modules/'], cwd=ROOT, text=True)
    if any(f'commit {sha}\tmodules/{name}\n' not in pins for name, sha in data['modules'].items()):
        return 'Saved run · module pins changed'
    return 'Module pins and test files matched at publication'


def publish(catalog, card, tag, page, ring):
    data = json.loads(ASSET.read_text())
    state = freshness(data)
    token = hashlib.sha256(ASSET.read_bytes()).hexdigest()[:12]
    for key, entries in rows(data).items():
        title, reference, href, scope, note = INFO[key]
        group = next(name for name, names in GROUPS.items() if key in names)
        total = sum(count for _, _, count in entries)
        counts = total, 0, 0
        blob = ' '.join([title, reference, scope, group, *(label for label, _, _ in entries)])
        catalog[key] = card(key, title, counts, tag_anchor=tag(key, href, title), category=group.title(),
                            scope=scope, url='/coverage/' + key, blob=blob)
        table = ''.join(f'<tr><th scope="row">{escape(label)}</th><td data-label="Execution">{escape(runtime)}</td>'
                        f'<td data-label="Passed">{n:,} / {n:,}</td></tr>' for label, runtime, n in entries)
        examples = 'examples/core/unicode' if key == 'unicode' else 'examples/module-libraries/entries'
        if key == 'international-hosts':
            examples = 'tests/coverage/international-hosts'
        content = f'''<section><div class="suite-overview"><div><h1>{title}</h1>
        <p><strong>{total:,} / {total:,} checks passed</strong> · {scope}</p>
        <p>{escape(note)}</p><p>{state} · {escape(data['utc'])}</p>
        <nav class="report-links"><a href="/coverage?category={group.title()}">{group.title()}</a>
        <a href="{href}">Reference</a><a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/{examples}">Examples</a>
        <a href="/assets/network-text.json?v={token}">Results and source hashes</a></nav></div>{ring(key, title, counts)}</div>
        <div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">Behavior</th><th scope="col">Execution</th>
        <th scope="col">Passed</th></tr></thead><tbody>{table}</tbody></table></div>
        <h2>Reproduce locally</h2><pre><code>python3 tests/coverage/standards/network_text.py</code></pre>
        <p>Counts apply to the listed checks. Each language run counts once per listed example or operation. Other platforms remain unverified in this run.</p></section>'''
        page(key, title, scope, content)


def publication_problems(site):
    """Catch an updated measurement paired with old detail pages or catalog cards."""
    asset = (site / 'assets/network-text.json').read_bytes()
    data = json.loads(asset)
    token = hashlib.sha256(asset).hexdigest()[:12]
    catalog = ' '.join((site / 'coverage.html').read_text().split())
    problems = []
    for key, entries in rows(data).items():
        page = site / 'coverage' / (key + '.html')
        total = sum(n for _, _, n in entries)
        # CI emits compact titles, while the committed pages use Prettier.
        titles = re.findall(rf'<title id="{key}-diagram-title">([^<]*)</title>', catalog)
        expected = f'{INFO[key][0]} · {total:,} passed, 0 failing, 0 untested'
        if len(titles) != 1 or titles[0].strip() != expected or f'href="/coverage/{key}"' not in catalog:
            problems.append(f'Missing or outdated {key} coverage card')
        detail = ' '.join(page.read_text().split()) if page.is_file() else ''
        if (f'/assets/network-text.json?v={token}' not in detail or
                f'{total:,} / {total:,} checks passed' not in detail or data['utc'] not in detail):
            problems.append(f'Missing or outdated {key} report')
    return problems


if __name__ == '__main__':
    import site_coverage
    from site_assets import version_assets, SITE
    site_coverage.render(refresh_all=False)
    pages = [SITE / 'coverage.html', *(SITE / 'coverage' / (name + '.html') for name in ('linux', 'android', *INFO, *site_coverage.site_numerics.INFO, *site_coverage.site_dates.INFO))]
    version_assets(pages)
    subprocess.run(['node_modules/.bin/prettier', '--write', *pages], cwd=ROOT, check=True)
    errors = publication_problems(SITE)
    if errors:
        raise SystemExit('\n'.join(errors))
