"""Publish measured Android field, type and enum behavior without crediting declarations."""

from collections import Counter
from html import escape
from hashlib import sha256
import json
import re
from pathlib import Path

import coverage_shards

ROOT = Path(__file__).resolve().parents[1]
REPORT = ROOT / 'site/assets/android-coverage.json'
# Ordered [id, name, kind] rows from constants.py --inventory on the pinned API 37 jar.
INVENTORY_SHA256 = 'fd47b94a0c2cc310a27d2573be52f21599040090bd7ff14de846ced8875a271f'
KINDS = {'type': 'Types', 'constructor': 'Constructors', 'method': 'Methods', 'field': 'Fields'}


def publish(report):
    # Probe IDs alone approach the asset limit once class batches are included.
    keys = ('results', 'probes') if any(p.get('types') or p.get('enums') for p in report['probes']) else ('results',)
    manifest = coverage_shards.publish('android', report, keys=keys)
    REPORT.write_bytes(coverage_shards.encode(manifest))


def check_enum(row, inventory, patched=()):
    owner, _, member = row['id'].partition('#')
    source = owner.replace('/', '.').replace('$', '.')
    methods = (f'values()[L{owner};', f'valueOf(Ljava/lang/String;)L{owner};')
    shared = owner in {'javax/net/ssl/SSLEngineResult$HandshakeStatus', 'javax/net/ssl/SSLEngineResult$Status'}
    shared = shared or (owner.startswith('java/') and owner in patched)
    if not (owner.startswith('android/') or shared) or not all(f'{owner}#{m}' in inventory for m in methods):
        raise ValueError('Unsupported Android enum owner')
    if row['kind'] == 'method' and member in methods and row['name'] == f'{source}.{member}':
        return
    field, _, descriptor = member.partition(':')
    if (row['kind'] != 'field' or not field.isidentifier() or descriptor != f'L{owner};'
            or row['name'] != f'{source}.{field}'):
        raise ValueError('Unsupported Android enum member')


def module_enums(probe):
    owners = list(dict.fromkeys(key.partition('#')[0] for key in probe.get('enums', [])
                                if key.startswith('java/')))
    if (probe.get('module_enums', []) != owners
            or (owners and not all(key.startswith('java/') for key in probe['enums']))):
        raise ValueError('Inconsistent Android enum module evidence')
    return owners


def check_readers(probe, packages, jar_digest):
    readers = probe.get('package_sources', {})
    required = {packages[key] for key in probe['fields'] if key in packages}
    if not required and not readers:
        return
    for key in probe['fields']:
        owner = key.partition('#')[0]
        if packages.get(key) != owner.rpartition('/')[0].replace('/', '.'):
            raise ValueError('Incorrect Android field access package')
    if (not required or probe.get('bootclasspath') != jar_digest
            or {name.rpartition('.')[0] for name in readers} != required
            or len(readers) != len(required)
            or not all(re.fullmatch(r'[0-9a-f]{64}', value) for value in readers.values())):
        raise ValueError('Missing or inconsistent Android package readers')


def check_evidence(report):
    # Preserve the entire inventory, including the identity of untested rows.
    entries = [[r['id'], r['name'], r['kind']] for r in report['results']]
    if sha256(coverage_shards.encode(entries)).hexdigest() != INVENTORY_SHA256:
        raise ValueError('Android inventory differs from the pinned API entries')

    # Successful reference programs emit one indexed line per assertion. The
    # recorded hash is over the ordered list of per-program stdout strings.
    names = set()
    expected = []
    for probe in report['probes']:
        count = sum(len(probe.get(key, [])) for key in ('fields', 'types', 'enums'))
        if (not count or probe['id'] in names or not re.fullmatch(r'[0-9a-f]{64}', probe.get('sha256', ''))):
            raise ValueError('Missing or duplicate Android batch evidence')
        names.add(probe['id'])
        expected.append(''.join(f'{index}:true\n' for index in range(count)))
    if not report['failed'] and (sha256(coverage_shards.encode(expected)).hexdigest()
                                 != report['measurement']['artifacts']['reference']):
        raise ValueError('Android reference output differs from the measured batches')


def read_report():
    report = coverage_shards.restore(json.loads(REPORT.read_text()))
    pin = json.loads((ROOT / 'tests/coverage/android/pin.json').read_text())
    if report['pin'] != pin or report['total'] != sum(pin['reference'].values()):
        raise ValueError('Android measurement does not match the pinned SDK')
    rows = report['results']
    measurement = report['measurement']
    canonical = json.dumps(measurement['capture'], separators=(',', ':'), ensure_ascii=False).encode()
    if (sha256(canonical).hexdigest() != measurement['capture_sha256']
            or not measurement['validated_before_and_after_freeze']
            or not measurement['artifacts_stable']):
        raise ValueError('Android execution inputs were not frozen consistently')
    inventory = {row['id'] for row in rows}
    if len(rows) != report['total'] or len(inventory) != len(rows):
        raise ValueError('Incomplete Android inventory')
    counts = Counter(row['status'] for row in rows)
    if set(counts) - {'pass', 'fail', 'untested'} or (counts['pass'], counts['fail'], counts['untested']) != (
            report['verified'], report['failed'], report['untested']):
        raise ValueError('Android totals disagree with individual results')
    if Counter(row['kind'] for row in rows) != pin['reference']:
        raise ValueError('Android API kinds differ from the full inventory')
    check_evidence(report)
    probed = [field for probe in report['probes'] for field in probe['fields']]
    types, enums, patched = [], [], set()
    loader = measurement.get('android_inputs', {}).get('SdkProbeLoader.java')
    packages = {r['id']: r['access_package'] for r in rows if r.get('access_package')}
    for probe in report['probes']:
        check_readers(probe, packages, pin['sha256'])
        patched.update(module_enums(probe))
        if 'types' in probe or 'enums' in probe:
            key = 'types' if 'types' in probe else 'enums'
            if (probe['fields'] or not probe[key] or ('types' in probe and 'enums' in probe)
                    or probe.get('classpath') != pin['sha256']
                    or probe.get('bootclasspath') != pin['sha256'] or not loader
                    or probe.get('loader_sha256') != loader):
                raise ValueError('Invalid Android class or enum probe for the pinned jar')
            (types if key == 'types' else enums).extend(probe[key])
    probed.extend(types)
    probed.extend(enums)
    type_ids, enum_ids = set(types), set(enums)
    measured = {row['id'] for row in rows if row['status'] != 'untested'}
    if len(set(probed)) != len(probed) or set(probed) != measured:
        raise ValueError('Android probes do not match measured SDK entries')
    boot_fields = {field for probe in report['probes'] if probe.get('bootclasspath') == pin['sha256']
                   for field in probe['fields']}
    for row in rows:
        if row['status'] == 'untested':
            if row.get('backends'):
                raise ValueError('Untested Android entry has executor results')
            continue
        if set(row['backends']) != {'reference', 'zx', 'native', 'portable'}:
            raise ValueError('Android entry is missing an execution result')
        if (row['status'] == 'pass') != all(value == 'pass' for value in row['backends'].values()):
            raise ValueError('Android entry disagrees with its execution results')
        if row['id'] in enum_ids:
            if row['id'].startswith(('java/', 'javax/')) and report['measurement'].get('enum_sdk') != 'android-37.0':
                raise ValueError('Shared enum requires the Android SDK profile')
            check_enum(row, inventory, patched)
            continue
        if row['id'] in type_ids:
            if (row['kind'] != 'type' or not row['id'].startswith(('android/', 'dalvik/', 'javax/', 'org/'))
                    or row['id'].replace('/', '.').replace('$', '.') != row['name']):
                raise ValueError('Invalid Android class identity probe')
            continue
        if row['kind'] != 'field':
            raise ValueError('Unsupported Android probe kind')
        key, descriptor = row['id'].rsplit(':', 1)
        if (descriptor not in ('I', 'B', 'S', 'C', 'D', 'F', 'J', 'Z', 'Ljava/lang/String;')
                or key.replace('/', '.').replace('$', '.').replace('#', '.') != row['name']):
            raise ValueError('Unsupported Android constant descriptor or name')
        if not key.startswith('android/') and row['id'] not in boot_fields:
            raise ValueError('Unverified Android boot class path constant')
    return report


def suite(report):
    # The complete evidence is fetched when the explorer initializes, rather
    # than duplicating the 99,518 declarations in the page's HTML.
    return dict(categories=list(KINDS.values()), summary=dict(features=report['total'], backends={}),
                features=[], results=[])


def content(report, scorecard, explorer):
    counts = (report['verified'], report['failed'], report['untested'])
    card = scorecard('android', 'Android', counts, scope='Java APIs')
    rows = []
    for kind, label in KINDS.items():
        totals = Counter(row['status'] for row in report['results'] if row['kind'] == kind)
        cells = ''.join(f'<td><a href="?category={label}&amp;state={state}#android-features">{totals[state]:,}</a></td>'
                        for state in ('pass', 'fail', 'untested'))
        rows.append(f'<tr><th scope="row">{label}</th>{cells}</tr>')
    types = ('Class checks resolve a binary name through its class loader, compare object identity, '
             'name and modifiers, and reject null instances. ' if any(p.get('types') for p in report['probes']) else '')
    remaining = ('Enum probes check names, ordinals, values() and valueOf(String) in the pinned jar. '
                 'Device behavior, constructors and other methods remain untested.'
                 if any(p.get('enums') for p in report['probes']) else
                 'Constructors, methods and other fields remain untested.')
    return (f'<section id="android"><h1>Android APIs</h1><div class="standards-grid">{card}</div>'
            '<p>Passing entries match the pinned Android SDK in ZX, native and portable execution. '
            'Probes exercise compile-time constants, including shared Java fields when selected. '
            f'{types}{remaining}</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">API kind</th>'
            '<th scope="col">Passed</th><th scope="col">Failing</th><th scope="col">Untested</th>'
            f'</tr></thead><tbody>{"".join(rows)}</tbody></table></div>'
            + explorer('android', suite(report), {}, label='Android', units='API entries')
            + '<details><summary>Reproduce / source hashes</summary>'
            '<pre><code>npm run coverage:android -- --report site/assets/android-coverage.json\n'
            'python3 scripts/site_coverage.py render</code></pre>'
            '<p>javac compiles each probe against android.jar. Class and enum probes load the jar at runtime. An isolated loader checks each SDK class source. '
            'No SDK stub methods are executed. Inventory decoding adds no passing credit.</p>'
            f'<p>Android {escape(report["pin"]["android_version"])} · API {escape(report["pin"]["api_level"])}</p>'
            f'<p class="digest">android.jar SHA-256 {report["pin"]["sha256"]}</p>'
            '<p><a id="android-download" href="/assets/android-coverage.json" download>Download measured results and source hashes</a></p>'
            '</details></section>')
