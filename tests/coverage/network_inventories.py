"""Pin the address grammar, canonical rendering and prefix rules under test."""
import hashlib
import json
from pathlib import Path
import sys
from urllib.request import urlopen

suite = sys.argv[1]
rules = {
    3986: ('3.2.2', ['IPv4address', 'dec-octet', 'IPv6address', 'h16', 'ls32']),
    5952: ('4', ['Leading zeros', 'Longest zero run', 'Single zero field', 'Equal runs', 'Lowercase']),
    4291: ('2.3', ['IPv6 prefix', 'IPv6 membership']),
    4632: ('3.1', ['IPv4 prefix', 'IPv4 membership']),
}
if suite == 'tcpip':
    rules = {
        791: ('3.1', ['ipv4-header', 'ipv4-length']),
        8200: ('3', ['ipv6-header', 'ipv6-length']),
        768: ('', ['udp-header', 'udp-checksum', 'udp-delivery']),
        9293: ('3', ['tcp-open', 'tcp-stream', 'tcp-close', 'tcp-retransmit']),
    }
elif suite != 'ip':
    raise ValueError(suite)
sources, features = [], []
for number, (section, names) in rules.items():
    url = f'https://www.rfc-editor.org/rfc/rfc{number}'
    text = urlopen(url + '.txt', timeout=20).read()
    if len(text) < 3000 or str(number).encode() not in text or b'<html' in text[:500]:
        raise ValueError(url)
    sources.append(dict(name='IETF networking specification', version=f'RFC {number}', url=url+'.txt',
                        sha256=hashlib.sha256(text).hexdigest(), license='IETF RFC terms in each document'))
    for name in names:
        features.append(dict(id=name.replace(' ', '-'), name=name, category=f'RFC {number}',
                             url=f'{url}.html' + (f'#section-{section}' if section else '')))
(Path(__file__).parent / suite / 'inventory.json').write_text(json.dumps({
    '$schema': '../inventory.schema.json', 'suite': suite, 'sources': sources,
    'features': features, 'excluded': []}, indent=2)+'\n')
