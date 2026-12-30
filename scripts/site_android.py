"""Publish measured Android field, type and enum behavior without crediting declarations."""

from collections import Counter
from html import escape
from hashlib import sha256
import json
import re
import sys
from pathlib import Path
from statistics import median

import coverage_shards

ROOT = Path(__file__).resolve().parents[1]
REPORT = ROOT / 'site/assets/android-coverage.json'
BENCHMARK = ROOT / 'tests/benchmarks/coverage/android-full.json'
# Ordered [id, name, kind] rows from constants.py --inventory on the pinned API 37 jar.
INVENTORY_SHA256 = 'fd47b94a0c2cc310a27d2573be52f21599040090bd7ff14de846ced8875a271f'
KINDS = {'type': 'Types', 'constructor': 'Constructors', 'method': 'Methods', 'field': 'Fields'}


def publish(report):
    # Probe IDs alone approach the asset limit once class batches are included.
    keys = ('results', 'probes') if any(p.get('types') or p.get('enums') for p in report['probes']) else ('results',)
    if 'captures' in report:
        keys += ('captures',)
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


TIME_UNIT = 'java/util/concurrent/TimeUnit'
TIME_UNIT_SHA256 = '742ee0bb94bd2737cd198f4f016df0f77542a75952a519ce6818a7aa79deb00d'


def check_enum_patch(owners, measurement):
    if TIME_UNIT not in owners:
        return False
    key = f'enum/java.base/{TIME_UNIT}.class'
    if owners != [TIME_UNIT] or measurement['artifacts'].get(key) != TIME_UNIT_SHA256:
        raise ValueError('Invalid isolated Android TimeUnit enum patch')
    return True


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


# Ordered [class, API IDs, source digest] from callbacks/generate.py --probes.
# The same output (true) is expected for each invocation, so bind every ID
# and its position to the actual generated implementation and caller.
# Distinct SDK groups can have the same size. Preserve every measured pair.
CALLBACK_SHA256 = {
    (1194, '95103731985da9e5c235a871012f7e799da54ff845029f816625f381fe69beaf'),
    (695, '7b8200edda1478dd6eedd76455a96e29e86fb29bc073f6bcf570c52529aac0dd'),
    (1889, 'af6f24a45990e19e0dc2548c76cdbd76b9883ccaff0b61da91ef644908ebc9da'),
    (701, '6d01aa6a3e36f7e3c266ac860dd55c20a21f87bb26e534d53792233d57edf1e2'),
    (2590, 'fffd69744270c081b2cba9b19ccb377e74cfb7e342efbba3582f1693d452aad2'),
    (1151, 'e2472f6eec2fe63c2ea5ad3ab781091128c7d1366c151ef5e2ffbcb18e76e3c3'),
    (1817, '537059ec31fe14be4355c65f0769c8e242285ed1c0314c68cda21543502e701e'),
    (2512, 'f13a4cb7970baf5f4b5bb32355a980ecb8e2c58eafc073580347976f0f5d0322'),
    (1135, '6f4dfa677f2c691b9f1767e0012fe7af10d487f748575f5b91e4be7f41a73ab8'),
    (1801, 'e83f5adc3819a2e2fa1e44e6bfb40d23cd1153139dcf115703e012361ffdba47'),
    (695, '12cb55d48d7c9a7a14f0af57243117d5c73fc6088e1dcbd91d972749be485f19'),
    (2496, 'c9fa4b50212ad22e51badd5783a3225091435c47d8cc62a490e15c1e46d85f29'),
    (1129, '96dad1fb8bbd369fcb592ac8a66889c0efd802a22559eafb9befadb20bcb0f47'),
    (666, '3d47041b27904c11d648c455a83d0a0af37d5dd6988a81d42fbd0da1a2fb9852'),
    (1795, '9f5a7693e0127f497ad6935075caae50794e2c0ca548cb1080b5874b88125f37'),
    (446, '01b79bc03792df04979b80297765a720e809a3ad9904651cc5b96b9e58ef4810'),
    (482, '6b422358640eea64a9bf5841ecfb06a8dbd6f92f9083b4eaee71e30a9c8b960d'),
    (1575, '409622376d39795d31a143ea84494484d4db5cae1422cd5d33ea7eae0f2d189d'),
    (1112, 'fd08eaad7a73bfe4834ad087cc0c3ff2fd997d87749a9f0815b4353d45d2dddb'),
    (2241, 'f54661854ab2b1c229e24b114f92f3f34544dc8ea246e6dfaa7ee44903a96bad'),
    (2277, '82a82f66f0e58921d22ff22444a4b15659b8521521f0da3813b7315a6328895a'),
    (1024, '7ffc84d69a1d64be80f3e494540e16eaf9c9297b67dc08be2b73a96709acea02'),
    (419, 'feef4ce3177385d77ad1bce288e0e46baa90194c37690af7e9e66a0da3f9880d'),
    (1443, 'f73661246d9ba4a3a16c45a2e4912bcfb5ead6c4d93f5b418e54c590578e18c0'),
    (377, '0c75b29848ea905721c4f05463a3b1b756ddb65e40fd219d09c7b70e0410a268'),
    (1401, 'c23fe11ced5fd7d24cca738d89fa98375397503b1560d860726e493f61147687'),
    (796, 'ce5b5a5704cbab4e4c3e627309643b631d737fde0dcad04abe29f648b784bc4e'),
    (1820, '9a7206700bf4e76ccd98a8ea16f6c4947f0c8b4e56ffeff0946cb61a3affbcc6'),
    (837, 'a9e51e2d7cb01faf5ddc93789f89786db1653cfab35fd6c2afd1f047bddc490f'),
    (168, 'adf135fe32388ae95fff1138ab5a03d81945836c6a921f0ad515f6ac198417e4'),
    (1005, '53dd315aa69d81c83eeda235dc8986e64d41d9ee9954eaeb195ed2137a05a426'),
    (265, 'e3f8b2963919545fe0aa68f4ad6d14a24ebbfcc3f2bcbfb92915902bb761938b'),
    (1102, 'e2add5813fd54a8146fa273797190733660455f05fb9926dfd682d4ccf5df2bf'),
    (433, 'dbfb63b732f3d697964aed399d1b190504d489724c1770afaf626b3e512b305d'),
    (1270, '2dcb330941540e9c7fa8bbd4e4a6bc6c32e447f89c111172b3ba3f8b049488c2'),
    (734, '6152b513e5d5bc491f1eacecd2f37a069a37db7b2078b889969556553c8bb492'),
    (120, '41a97e06cc71aaea83e97ae4b608a65c50ce70792003a10486941d985bac44a7'),
    (854, '83bcf44d8d4aa9a02add37b219ba4149cc0b1dc324dd5ae5bab386fa1a9f5f07'),
    (677, '6eb42402636b808f872be6e8e5526d3f38222dd4cb304b8ee72f8c6f2a86fb71'),
    (80, '135e0663edb2cc2bdb47e77756c5049b56be70ff823c671bb084da9e50b22547'),
    (757, '0f70baed9f55e877fb58b19d43e36f51c86ef0b5d281afbecde4a066a9d51bc7'),
    (514, 'c4fe4123b125c3ab059645c0e77e67b2e2001b69bf85901bdcc8db5c0398d73c'),
    (78, '65aa723f78da1133e7af1efe28c23f1c9f196cb0606193ba20302e5448619d7f'),
    (592, '8feac045db928ee0cf642a46df8a2be2c74f125f03a86ec6abba8d6ff7cb7475'),
    (77, '526b67399b3347ee7deac28f2d649a3426c8657c3e6a87248aba7c6494b509ff'),
    (553, 'a532b280265f16ddbb89c08652cff7225e1104ae1a1f1417d6d94bf2c0de1e00'),
    (150, '57fa63ef5c872bdd8838b3662811ac5f408563f9bf0f0e43c5d31e5e343068a9'),
    (476, 'd486cb50ce063723905c390ed408394df98d660beb3594cb03f4af6f8ee2e83f'),
    (459, '0fff4ef690634c38d962d1b45e5ffed62918c37dc666ea20cbd20212bade7cd2'),
}


# Ordered class name, declared method IDs and executable source from functions.py.
FUNCTION_SHA256 = {
    41: '49fbb200936a25aaee35bc79bce93cbfd9dc8b76aaf6cee8f8bab7d01db2be28',
    47: '82eb687bdfc1bb6c8eeaa33a0a9d24ae5b793394b29462924902c8ff8d00ec72',
}


def check_functions(probe, measurement):
    keys = probe.get('callbacks', [])
    if 'module_functions' not in probe and ('module_callbacks' in probe or not any(k.startswith('java/') for k in keys)):
        return False
    inputs = measurement['android_inputs']
    contract = [probe['id'], keys, probe['sha256']]
    owners = list(dict.fromkeys(key.partition('#')[0] for key in keys))
    if (sha256(coverage_shards.encode(contract)).hexdigest() != FUNCTION_SHA256.get(len(keys))
            or probe.get('module_functions') != [f'{type_module(owner)}/{owner}' for owner in owners]
            or 'bootclasspath' in probe or 'module_types' in probe
            or measurement.get('enum_sdk') != 'android-37.0'
            or not inputs.get('java-types/functions.py') or not inputs.get('java-types/java_types.py')):
        raise ValueError('Invalid Android function interface evidence')
    return True


def check_java_callbacks(probe, measurement):
    if 'module_callbacks' not in probe:
        return False
    keys = probe.get('callbacks', [])
    owners = list(dict.fromkeys(key.partition('#')[0] for key in keys))
    inputs = measurement['android_inputs']
    if (not owners or not all(owner.startswith('java/') for owner in owners)
            or probe['module_callbacks'] != [f'{type_module(owner)}/{owner}' for owner in owners]
            or 'module_types' in probe or 'module_functions' in probe
            or not probe.get('bootclasspath') or measurement.get('enum_sdk') != 'android-37.0'
            or not all(inputs.get(path) for path in ('callbacks/generate.py', 'java-types/java_types.py',
                                                     'java-types/bootstrap.py', 'java-types/functions.py'))):
        raise ValueError('Invalid Android Java callback module evidence')
    return True


def check_dispatch(probes):
    callbacks = [[p['id'], p['callbacks'], p['sha256']] for p in probes
                 if 'callbacks' in p and 'module_functions' not in p]
    count = sum(len(ids) for _, ids, _ in callbacks)
    if callbacks and (count, sha256(coverage_shards.encode(callbacks)).hexdigest()) not in CALLBACK_SHA256:
        raise ValueError('Inconsistent Android callback contracts')


def type_module(key):
    if key.startswith(('java/awt/', 'java/beans/')):
        return 'java.desktop'
    if key.startswith('java/sql/'):
        return 'java.sql'
    if key.startswith('java/util/logging/'):
        return 'java.logging'
    if key.startswith('java/util/prefs/'):
        return 'java.prefs'
    return 'java.base'


def check_modules(probe, measurement):
    modules = probe.get('module_types', [])
    required = [key for key in probe.get('types', []) if key.startswith('java/')]
    if not required and not modules:
        return False
    if (not required or required != probe['types']
            or modules != [f'{type_module(key)}/{key}' for key in required]
            or measurement.get('enum_sdk') != 'android-37.0'
            or not measurement['android_inputs'].get('java-types/java_types.py')):
        raise ValueError('Invalid Android Java type module evidence')
    return True


# Sorted [binary name, class file SHA-256] pairs for the isolated java.base
# patch, independently read from the pinned API 37 archive.
ISOLATED_SHA256 = '7aa4522ab440f68be721dc4333e8474257c7913f7794cf942fff37beaa37ae7d'


def check_isolated(probes, artifacts):
    patches = {key: value for key, value in artifacts.items() if key.startswith('isolated/')}
    batches = [p['types'] for p in probes if 'java/util/zip/ZipFile' in p.get('types', ())]
    if not batches and not patches:
        return
    if len(batches) != 1:
        raise ValueError('Missing or duplicate isolated Android type batch')
    entries = [[name, patches.get(f'isolated/java.base/{name}.class')] for name in sorted(batches[0])]
    if len(patches) != len(entries) or sha256(coverage_shards.encode(entries)).hexdigest() != ISOLATED_SHA256:
        raise ValueError('Invalid isolated Android class hashes')


def check_evidence(report):
    # Preserve the entire inventory, including the identity of untested rows.
    entries = [[r['id'], r['name'], r['kind']] for r in report['results']]
    if sha256(coverage_shards.encode(entries)).hexdigest() != INVENTORY_SHA256:
        raise ValueError('Android inventory differs from the pinned API entries')

    check_dispatch(report['probes'])
    if any('callbacks' in p and 'module_functions' not in p for p in report['probes']):
        inputs = report['measurement']['android_inputs']
        for path in ('callbacks/generate.py', 'callbacks/verify.ts', 'callbacks/dispatch_reference.py'):
            if not re.fullmatch(r'[0-9a-f]{64}', inputs.get(path, '')):
                raise ValueError(f'Missing Android callback verifier input {path}')
    check_isolated(report['probes'], report['measurement']['artifacts'])
    # Callback classes emit one boolean per dispatch. Other programs index each line. The
    # recorded hash is over the ordered list of per-program stdout strings.
    names = set()
    expected = []
    for probe in report['probes']:
        count = sum(len(probe.get(key, [])) for key in ('fields', 'types', 'enums', 'callbacks'))
        if (not count or probe['id'] in names or not re.fullmatch(r'[0-9a-f]{64}', probe.get('sha256', ''))):
            raise ValueError('Missing or duplicate Android batch evidence')
        names.add(probe['id'])
        expected.append('true\n' * count if 'callbacks' in probe else
                        ''.join(f'{index}:true\n' for index in range(count)))
    if not report['failed'] and (sha256(coverage_shards.encode(expected)).hexdigest()
                                 != report['measurement']['artifacts']['reference']):
        raise ValueError('Android reference output differs from the measured batches')


def check_imports(measurement):
    imports = [item for item in measurement['capture']['inputs']
               if item['path'].startswith(('modules/', 'src/compiler/frontends/c99/include/'))
               or item['path'] in ('src/compiler/frontends/java/calendar.c', 'src/compiler/frontends/java/numeric.c',
                                   'src/compiler/shared/jvm/calendar.c', 'src/compiler/shared/jvm/tables.bin')]
    if not imports or sha256(coverage_shards.encode(imports)).hexdigest() != measurement.get('frozen_imports_sha256'):
        raise ValueError('Android SDK import digest mismatch')


# These are separate frozen comparisons against the same SDK inventory. Keep
# their original hashes, batch timings and references in the download.
CAPTURES = {
    'archives': 'ZIP, GZIP and JAR streams', 'arithmetic': 'Math and StrictMath',
    'blocks': 'Unicode blocks', 'boot_dispatch': 'Bootstrap interface calls',
    'camera': 'Camera metadata keys', 'fields': 'Java object fields',
    'collections': 'Collections', 'dispatch': 'SDK interface calls', 'exceptions': 'Exception constructors',
    'data': 'Properties and CRC32C', 'framework_dispatch': 'Android framework overrides',
    'framework': 'Colors, view sizes and Bluetooth values', 'libcore': 'Java core libraries',
    'heap_buffers': 'Heap buffers and byte order',
    'libraries': 'SQL, JavaBeans and XML', 'streams': 'Streams',
    'float_geometry': 'Floating-point graphics geometry and half precision',
    'graphics_geometry': 'Points, rectangles and insets',
    'rfc822': 'Email address tokens and cursor boundaries',
    'segments': 'Prescribed text segment boundaries',
    'text_boundaries': 'SegmentFinder construction and UTF-16 offsets',
    'splitter': 'Reusable text delimiter iterator',
    'spans': 'Spanned strings, selection, text styles and speech arguments',
    'sparse_arrays': 'Primitive sparse arrays, ordered lookup and cloning',
    'sparse_objects': 'Object sparse arrays, deferred removal and content comparison',
    'health_units': 'Health Connect units, values, exercise goals, laps, segments, route locations, timestamped samples and sleep stages',
    'print_attributes': 'Print attributes, document information and page ranges',
    'rs_vectors': 'RenderScript vectors, matrix transforms and field packing',
    'measure_units': 'ICU measurement units, aliases and time unit order',
    'text_classification': 'TextUtils graphic characters, digits and capitalization',
    'text_utils': 'TextUtils search, copying, joining and splitting',
    'types': 'Bootstrap types', 'utilities': 'Java utilities', 'versions': 'ICU version values',
    'xml_dispatch': 'Abstract XML calls',
}


# Bind the original ordered inventory and generated Java callers together.
# Several batches have identical output, so stdout alone cannot identify them.
CALLER_HASHES = {
    'archives': '99726dd1b88b9e253722f919263471b4dface4f964fc1d143c4b516949c8f1c9',
    'arithmetic': '30c69f99b6b26e79fe207962cbccf96fa6a792c71468853a95ffcf92acac9166',
    'blocks': '88a801f996ca3267fb571ed90042cf1dd248064ec33ccee62765a622a4cd011c',
    'data': 'a4bfa75e2bbccb4ad33ba5cf0732b6f6951df7d170bfa9d491f1d9520a7cc7b4',
    'fields': 'e72ff8e9db0e05056442fb9b66f37d0946a7f9e3d05abae21bb81ae98f8f036e',
    'collections': '6faecb374c13908558418e7dbdf988ddabf49ee9342b10caa548288576f52f7f',
    'exceptions': '510b7ed1d34616d600e99e043e10715466ba82c64e28c80c13f555e47c23d3f0',
    'framework': '1a5d114c3f20744d0abe9cf30b54ac0a0e89d51ca90977fabe9ae45ae2e9400d',
    'heap_buffers': 'fb70292512a5be10d2a1f0d813d92a47b6531359a51939a17045e389c3f04484',
    'libcore': '837f7bd16c1a37ac960e79ee562772c88197bfdeb9e5b378a1b09eebeec8a4a5',
    'libraries': 'a5daf6a7e890ba0f52319353b25ac00a859126c14b7b7c7082b3248bcc08782f',
    'streams': '3439a96ce7a7a81304bdf5304fb760ef6294ec7083766e120a1c7587297761fc',
    'types': '906930c7ff5109ba74021b6f19fe4d00d438090a44c711976951a756adb64261',
    'utilities': '70eff59f2fd16f1148ef943a0f58f96f3e1cc68594224f0f037f0f3e8b452d39',
}


def combine(base, captures):
    # The SDK fixture builders use sibling imports. Keep their search paths
    # out of the rest of the site renderer.
    paths = sys.path[:]
    try:
        sys.path.insert(0, str(ROOT / 'tests/coverage/android/aosp'))
        import summary
    finally:
        sys.path[:] = paths
    inventory = {row['id']: row['kind'] for row in base['results']}
    sources = {}
    seen = set()
    for capture in captures:
        suite = capture['suite']
        if suite in seen or suite not in CAPTURES:
            raise ValueError('Unknown or duplicate Android capture')
        seen.add(suite)
        ids = summary.check(capture, inventory, suite)
        if suite not in summary.DISPATCH and suite not in summary.SOURCE_FIXTURES:
            callers = [[name, probe['ids'], capture['artifacts'][name + '.java']]
                       for name, probe in capture['probes'].items()]
            if sha256(coverage_shards.encode(callers)).hexdigest() != CALLER_HASHES[suite]:
                raise ValueError('Android methods do not match the measured callers')
        for key in ids:
            sources.setdefault(key, suite)
    # Preserve every SDK outcome, including failures. A repeated check of a
    # passing entry contributes no additional credit.
    results = []
    added = 0
    for row in base['results']:
        suite = sources.get(row['id'])
        if suite and row['status'] == 'untested':
            row = dict(row, status='pass', capture=suite, backends=dict.fromkeys(EXECUTORS, 'pass'),
                       detail=f'{CAPTURES[suite]} compared with the pinned Android reference.')
            added += 1
        results.append(row)
    return dict(base, results=results, verified=base['verified'] + added, untested=base['untested'] - added,
                captures=captures, sdk_verified=base['verified'], sdk_scope=base['scope'],
                scope=base['scope'] + ' Additional host comparisons use the pinned SDK and Android sources.')


def _sdk_base(report):
    # Discard all credit from the previous source comparisons. Their fixtures
    # can change independently of the frozen SDK probes and inventory.
    if 'captures' not in report:
        return report
    base = dict(report)
    del base['captures']
    base['scope'] = base.pop('sdk_scope')
    base['verified'] = base.pop('sdk_verified')
    base['untested'] = base['total'] - base['verified'] - base['failed']
    base['results'] = [dict(id=r['id'], name=r['name'], kind=r['kind'], status='untested')
                       if 'capture' in r else r for r in report['results']]
    return base


def sdk_only(report):
    # A combined report being displayed must reproduce every attributed row.
    base = _sdk_base(report)
    if 'captures' in report and combine(base, report['captures']) != report:
        raise ValueError('Inconsistent Android capture results')
    return base


def combined_report():
    base = read_report()
    captures = []
    for key in CAPTURES:
        path = BENCHMARK.with_name(f'android-aosp-{key}.json')
        capture = json.loads(path.read_text())
        if capture['suite'] != key:
            raise ValueError(f'Unexpected Android capture in {path.name}')
        captures.append(capture)
    return combine(base, captures)


def read_report():
    # Validate the SDK measurement against its own probes. combined_report()
    # validates the current captures before awarding any additional passes.
    report = _sdk_base(coverage_shards.restore(json.loads(REPORT.read_text())))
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
    check_imports(measurement)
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
    types, enums, patched, callbacks = [], [], set(), []
    loader = measurement.get('android_inputs', {}).get('SdkProbeLoader.java')
    packages = {r['id']: r['access_package'] for r in rows if r.get('access_package')}
    for probe in report['probes']:
        check_readers(probe, packages, pin['sha256'])
        owners = module_enums(probe)
        patched.update(owners)
        isolated_enum = check_enum_patch(owners, measurement)
        function = check_functions(probe, measurement)
        java_callback = check_java_callbacks(probe, measurement)
        module = check_modules(probe, measurement) or function or java_callback or isolated_enum
        kinds = [key for key in ('types', 'enums', 'callbacks') if key in probe]
        if kinds:
            key = kinds[0]
            expected_loader = measurement['android_inputs'].get('java-types/JavaTypeLoader.java') if module else loader
            if (len(kinds) != 1 or probe['fields'] or not probe[key]
                    or probe.get('classpath') != pin['sha256']
                    or (not function and probe.get('bootclasspath') != pin['sha256'])
                    or not expected_loader or probe.get('loader_sha256') != expected_loader
                    or (key == 'callbacks' and not function
                        and not measurement['android_inputs'].get('callbacks/generate.py'))):
                raise ValueError('Invalid Android executable probe for the pinned jar')
            {'types': types, 'enums': enums, 'callbacks': callbacks}[key].extend(probe[key])
    probed.extend(callbacks)
    callback_ids = set(callbacks)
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
        if row['id'] in callback_ids:
            if row['kind'] != 'method' or not row['id'].startswith(('android/', 'javax/', 'org/', 'java/')):
                raise ValueError('Invalid Android interface method')
            if row['id'].startswith(('javax/', 'org/')) and measurement.get('enum_sdk') != 'android-37.0':
                raise ValueError('Shared callback requires the Android SDK profile')
            continue
        if row['id'] in enum_ids:
            if row['id'].startswith(('java/', 'javax/')) and report['measurement'].get('enum_sdk') != 'android-37.0':
                raise ValueError('Shared enum requires the Android SDK profile')
            check_enum(row, inventory, patched)
            continue
        if row['id'] in type_ids:
            if (row['kind'] != 'type' or not row['id'].startswith(('android/', 'dalvik/', 'java/', 'javax/', 'org/'))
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


EXECUTORS = {'reference': 'Reference JVM', 'zx': 'ZX', 'portable': 'Portable', 'native': 'Native'}


def benchmark_table(report, benchmark):
    """Show only the timing capture for these exact batches and frozen inputs."""
    measurement = report['measurement']
    check_imports(measurement)
    metric = ('Sum of launch-to-exit times including stdout over all selected batches, '
              'one warmup and nine rotating rounds per batch')
    if (report['failed'] or not measurement.get('imports_stable') or benchmark.get('metric') != metric or
            benchmark.get('frozen_imports_sha256') != measurement.get('frozen_imports_sha256') or
            any(benchmark.get(key) != report[key] for key in ('pin', 'reference', 'total', 'verified')) or
            any(benchmark.get(key) != measurement[key]
                for key in ('android_inputs', 'enum_sdk', 'capture_sha256', 'artifacts'))):
        raise ValueError('Android SDK benchmark differs from the measured build')
    batches = []
    for probe in report['probes']:
        count = sum(len(probe.get(key, [])) for key in ('fields', 'types', 'enums', 'callbacks'))
        batch = dict(id=probe['id'], sha256=probe['sha256'], count=count)
        if 'package_sources' in probe:
            batch['package_sources'] = probe['package_sources']
        batches.append(batch)
    if (not batches or benchmark.get('batches') != batches or
            sum(batch['count'] for batch in batches) != report['verified']):
        raise ValueError('Android SDK timing batches differ from the executed probes')
    samples = benchmark.get('samples_ns', {})
    if (set(samples) != set(EXECUTORS) or
            any(not isinstance(values, list) or len(values) != 9 or
                any(type(n) is not int or n <= 0 for n in values) for values in samples.values())):
        raise ValueError('Incomplete Android SDK benchmark samples')
    medians = {name: median(values) for name, values in samples.items()}
    if benchmark.get('median_ns') != medians:
        raise ValueError('Incorrect Android SDK benchmark medians')
    rows = ''.join(f'<tr><th scope="row">{label}</th><td>{medians[name] / 1_000_000:,.3f}</td></tr>'
                   for name, label in EXECUTORS.items())
    return ('<h2 id="android-sdk-benchmarks">SDK benchmarks</h2>'
            f'<p>Each round runs {len(batches):,} batches covering the {report["verified"]:,} passing entries. '
            'The table shows the median of nine round totals in milliseconds. Each batch runs once '
            'to warm up, then the executors rotate. Times include process startup and output. '
            'These measurements run on a host computer and exclude compilation.</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">Executor</th>'
            f'<th scope="col">Median time (ms)</th></tr></thead><tbody>{rows}</tbody></table></div>')


def capture_table(captures):
    rows = []
    for capture in captures:
        samples = capture['samples_ns']
        cells = []
        for executor in EXECUTORS:
            rounds = zip(*(batch[executor] for batch in samples.values()), strict=True)
            cells.append(f'<td>{median(map(sum, rounds)) / 1_000_000:,.3f}</td>')
        label = CAPTURES[capture['suite']]
        rows.append(f'<tr><th scope="row">{label}</th><td>{capture["verified"]:,}</td>{"".join(cells)}</tr>')
    headings = ''.join(f'<th scope="col">{label}</th>' for label in EXECUTORS.values())
    return ('<h2>Additional Android comparisons</h2>'
            '<p>Each row is a separate build. Times are median round totals in milliseconds across nine '
            'rounds after one warmup. They include startup and output. The download includes each build’s '
            'input hashes, individual samples and API identifiers.</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">Comparison</th>'
            f'<th scope="col">APIs</th>{headings}</tr></thead><tbody>{"".join(rows)}</tbody></table></div>')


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
    dispatch = ('Callback probes test calls through SDK interfaces to app implementations. '
                if any(p.get('callbacks') for p in report['probes']) else '')
    remaining = ('Enum probes check names, ordinals, values() and valueOf(String) in the pinned jar. '
                 'Device behavior, constructors and other methods remain untested.'
                 if any(p.get('enums') for p in report['probes']) else
                 'Constructors, methods and other fields remain untested.')
    timings = ''
    if report.get('captures'):
        remaining = ('Additional host checks exercise Android source implementations and app overrides. '
                     'Each API counts once across independent builds. Device services remain untested.')
    if not report['failed']:
        timings = benchmark_table(sdk_only(report), json.loads(BENCHMARK.read_text()))
        if report.get('captures'):
            timings += capture_table(report['captures'])
    return (f'<section id="android"><h1>Android APIs</h1><div class="standards-grid">{card}</div>'
            '<p>Passing entries match the pinned Android SDK in ZX, native and portable execution. '
            'Probes exercise compile-time constants, including shared Java fields when selected. '
            f'{types}{dispatch}{remaining}</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">API kind</th>'
            '<th scope="col">Passed</th><th scope="col">Failing</th><th scope="col">Untested</th>'
            f'</tr></thead><tbody>{"".join(rows)}</tbody></table></div>'
            + timings
            + explorer('android', suite(report), {}, label='Android', units='API entries')
            + '<details><summary>Reproduce / source hashes</summary>'
            '<pre><code>npm run coverage:android -- --report site/assets/android-coverage.json\n'
            'python3 scripts/site_coverage.py render</code></pre>'
            '<p>The SDK comparison compiles probes against android.jar. Class and enum probes load the jar at runtime. An isolated loader checks each SDK class source. '
            'The additional comparisons are documented in tests/coverage/android/aosp/README.md. No SDK stub methods are executed. Inventory decoding adds no passing credit.</p>'
            f'<p>Android {escape(report["pin"]["android_version"])} · API {escape(report["pin"]["api_level"])}</p>'
            f'<p class="digest">android.jar SHA-256 {report["pin"]["sha256"]}</p>'
            '<p><a id="android-download" href="/assets/android-coverage.json" download>Download measured results and source hashes</a></p>'
            '</details></section>')
