"""Validate independent SDK captures and count their union without publishing it."""
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import re
from statistics import median
import sys

import arithmetic
import blocks
import boot_types
import boxed
import camera_keys
import heap_buffers
import libcore
import object_fields
import reference
import versions
from libcore import LIBRARIES, LIBRARY_MODULE, STREAM_OWNERS, STREAM_SUPPORT, UTILITY_OWNERS

ROOT = Path(__file__).resolve().parents[4]
sys.path.insert(0, str(ROOT / 'website/scripts'))
import site_android
from coverage_shards import encode


# Ordered [caller, declared method IDs, caller source hash] from the pinned
# SDK. Boolean output alone cannot identify a method or distinguish overloads.
DISPATCH = {
    'dispatch': ([], 'ead4b17c0136a917f6aec478dbfb9fd234b68baba10a7166adb56f4cde9cb28a'),
    'boot_dispatch': (['java.base'], 'd69d869402d6240279926c22d842f4edf3dbb4019dab132d0b63422021c660b3'),
    'framework_dispatch': ([], 'f20f196d808bdb131db7b90317bd6a16cb3db22006ab2be1c983fd34a22ba66a'),
    'xml_dispatch': (['java.xml'], '54dda3693e3f9c8a875fd9e89258726d79fb4a062ed2e87c414483c6b2a29cd7'),
}


def check_dispatch(report, suite, required):
    modules, digest = DISPATCH[suite]
    artifacts = report['artifacts']
    required.update(('callbacks/generate.py', 'callbacks/dispatch_reference.py', 'java-types/bootstrap.py',
                     'java-types/functions.py', 'java-types/java_types.py'))
    if suite != 'dispatch':
        required.add('aosp/boot_dispatch.py')
        if suite in ('xml_dispatch', 'framework_dispatch'):
            required.add('aosp/xml_dispatch.py')
        if suite == 'framework_dispatch':
            required.add('aosp/framework_dispatch.py')
    else:
        required.update(('SdkProbeLoader.java', 'java-types/JavaTypeLoader.java',
                         'classes/SdkProbeLoader.class', 'classes/JavaTypeLoader.class'))
    if not modules and artifacts.get('android.jar') != report['sdk_sha256']:
        raise ValueError('Unexpected dispatch jar')
    contract = []
    for name, probe in report['probes'].items():
        if probe['output'] != 'true\n' * len(probe['ids']):
            raise ValueError('Dispatch assertion failed')
        contract.append([name, probe['ids'], artifacts.get(name + '.java')])
    if report.get('modules', []) != modules or sha256(encode(contract)).hexdigest() != digest:
        raise ValueError('Incorrect dispatch module, caller or method order')


# Ordered caller IDs, source hash and expected output extracted from the pinned
# SDK and source archive. The site builder has neither archive installed.
SOURCE_FIXTURES = {
    'float_geometry': '4f32e3f448fde5284f8200a39d31eb2aede14017c3b8b4a5f048efc7f169f95a',
    'sparse_objects': '93cc13ed7155d3fa30ae0f0bb4bdf26ec5945f20361053edac36cac45efe6cca',
    'sparse_arrays': 'c332e4e548c5bde34562511a65d89790b6f26ea1ba0d79fb48a54f20d9c66ee6',
    'spans': 'e7138bdecd4cf4a4fb344cdc95dc06b2eb66eee5ff81a5ad469fef13292aa5b6',
    'splitter': '00248078c809d85de5635dafe0879bd737bcff145b54816457a4c3b85c6655c1',
    'text_boundaries': '47a99670217b8f3e4a7f85a0efdcebca66f76ef62f62de9c86da19e41db56a85',
    'segments': '32960e28cddcb0ae35aec1c9b6697296469af940f7f17635ee8264b1c602867b',
    'rfc822': '38e3b9253e4b883b4bd5044359e7d4a8d1c6436e8910a4232a99bc25f1a4fdab',
    'graphics_geometry': '3726ca98bb692101b4e7ef85953cb1fac5a39b2b2fe3ae97fbbfae3592be929c',
    'health_units': '4e278b89e95aabe22679ef4a33e6f0e83915c3266a4cff942f3c1c541d10d80e',
    'print_attributes': '876d68ef7e6383339013f3be7dd5eb1d0f5879a02de63345d8adedc4bbb4e025',
    'rs_vectors': '4404d85e1e7c8c27130ebf56d2d461d25f244117a385ef8b18578678527770c0',
    'measure_units': '7b58f955b3ae9ec34a9091d01fb6fc60f4044819f183d3a5440ce15e49de2923',
    'text_classification': 'ed32095be82125efea7b864a9e3dec0dd5fab74af357416c210140acf30968b1',
    'text_utils': '15f472766e5e961c91d4aed503dd8372e7299d0d3b4c220634fa1deebc23f46d',
    'camera': 'cd6e8d45fe3bd60f669da99d6c8b663bb0417e210bdcb2325af4ce6ee2d96e00',
    'versions': '926b2fd3db8d32d2b75e2e585145140f312f549ff48bbbad39d340e359d77ac4',
}
RELOCATED = {'boxed': boxed, 'heap_buffers': heap_buffers, 'arithmetic': arithmetic}
TEXT_FIXTURES = {
    'text_utils': ('TextOperations', 20, 46, ('GetChars', 'RunText', 'TextUtils')),
    'text_classification': ('TextClassification', 4, 30, ('InputType', 'TextUtils')),
}
VALUE_CLASSES = {
    'sparse_objects': {'android/util/' + name for name in (
        'SparseArray', 'LongSparseArray', 'UtilConfig', 'EmptyArray', 'ContainerHelpers')} |
        {'com/android/internal/util/ArrayUtils', 'com/android/internal/util/GrowingArrayUtils'},
    'sparse_arrays': {'android/util/' + name for name in (
        'SparseIntArray', 'SparseLongArray', 'SparseBooleanArray', 'UtilConfig', 'EmptyArray', 'ContainerHelpers')} |
        {'com/android/internal/util/ArrayUtils', 'com/android/internal/util/GrowingArrayUtils'},
    'spans': {'android/content/res/Configuration', 'android/text/Annotation', 'android/os/BaseBundle',
              'android/os/PersistableBundle', 'android/text/style/TtsSpan'} |
        {'android/text/style/TtsSpan$' + stem + 'Builder' for stem in (
            '', 'SemioticClass', 'Text', 'Time', 'Duration', 'Date', 'Telephone', 'Electronic', 'Digits',
            'Verbatim', 'Cardinal', 'Ordinal', 'Decimal', 'Fraction', 'Measure', 'Money')} |
        {'android/text/style/' + name + 'Span' for name in (
            'AbsoluteSize', 'BackgroundColor', 'ForegroundColor', 'Bullet', 'Quote', 'RelativeSize', 'ScaleX',
            'Style', 'Strikethrough', 'Underline', 'Superscript', 'Subscript', 'NoWritingTools', 'URL',
            'SuggestionRange')} | {'android/text/' + name for name in (
        'Selection', 'Selection$START', 'Selection$END', 'Selection$MEMORY', 'Selection$MemoryTextWatcher',
        'SpannableString', 'SpannedString', 'SpannableStringInternal', 'Spanned', 'Spannable', 'Spannable$Factory',
        'NoCopySpan', 'NoCopySpan$Concrete', 'SpanWatcher', 'TextWatcher', 'GetChars', 'TextUtils')} |
        {'libcore/util/EmptyArray', 'com/android/internal/util/ArrayUtils', 'com/android/internal/util/GrowingArrayUtils'},
    'splitter': {'android/text/TextUtils', 'android/text/TextUtils$StringSplitter',
                 'android/text/TextUtils$SimpleStringSplitter'},
    'text_boundaries': {'android/text/SegmentFinder', 'android/text/Spanned', 'android/text/TextUtils'},
    'segments': {'android/text/SegmentFinder', 'android/text/SegmentFinder$PrescribedSegmentFinder',
                 'com/android/internal/util/Preconditions'},
    'rfc822': {'android/text/util/Rfc822Token', 'android/text/util/Rfc822Tokenizer'},
    'graphics_geometry': {'android/graphics/Point', 'android/graphics/Rect', 'android/graphics/Insets',
                          'android/graphics/Rect$UnflattenHelper', 'android/text/TextUtils'},
    'health_units': {'android/health/connect/datatypes/units/' + name for name in (
        'BloodGlucose', 'Energy', 'Length', 'Mass', 'Percentage', 'Power', 'Pressure',
        'Temperature', 'TemperatureDelta', 'Velocity', 'Volume')},
    'print_attributes': {'android/print/PrintAttributes', 'android/print/PrintAttributes$Builder',
                         'android/print/PrintDocumentInfo', 'android/print/PrintDocumentInfo$Builder',
                         'android/print/PageRange', 'android/print/PrintAttributes$MediaSize',
                         'android/print/PrintAttributes$Margins', 'android/print/PrintAttributes$Resolution',
                         'android/text/TextUtils', 'com/android/internal/util/Preconditions'},
    'rs_vectors': {f'android/renderscript/{kind}{width}' for width in (2, 3, 4)
                   for kind in ('Byte', 'Short', 'Int', 'Long', 'Float', 'Double')} |
                  {f'android/renderscript/Matrix{width}f' for width in (2, 3, 4)} |
                  {'android/renderscript/FieldPacker', 'android/renderscript/RSIllegalArgumentException',
                   'android/renderscript/RSRuntimeException'},
    'measure_units': {'android/icu/' + name for name in (
        'impl/BMPSet', 'impl/units/MeasureUnitImpl', 'text/UTF16', 'text/UnicodeSet', 'util/Currency',
        'util/MeasureUnit', 'util/MeasureUnit$Factory', 'util/MeasureUnit$1', 'util/MeasureUnit$2',
        'util/MeasureUnit$3', 'util/TimeUnit')},
}
for outer, nested in [
        ('ExerciseCompletionGoal', ('Distance', 'DistanceWithVariableRest', 'Steps', 'Duration', 'Repetitions',
                                    'TotalCaloriesBurned', 'ActiveCaloriesBurned', 'Unknown', 'Unspecified')),
        ('ExercisePerformanceGoal', ('Power', 'Speed', 'Cadence', 'HeartRate', 'Weight', 'RateOfPerceivedExertion',
                                     'Amrap', 'Unknown'))]:
    owner = 'android/health/connect/datatypes/' + outer
    VALUE_CLASSES['health_units'].add(owner)
    VALUE_CLASSES['health_units'].update(owner + '$' + name + 'Goal' for name in nested)
VALUE_CLASSES['health_units'].update('android/health/connect/datatypes/' + name for name in (
    'TimeInterval', 'TimeInterval$TimeIntervalHolder', 'validation/ValidationUtils', 'ExerciseLap', 'ExerciseLap$Builder',
    'ExerciseSegment', 'ExerciseSegment$Builder', 'ExerciseRoute', 'ExerciseRoute$Location', 'ExerciseRoute$Location$Builder'))
for outer, nested in [('HeartRateRecord', 'HeartRateSample'), ('StepsCadenceRecord', 'StepsCadenceRecordSample'),
                      ('PowerRecord', 'PowerRecordSample'), ('SpeedRecord', 'SpeedRecordSample'),
                      ('SkinTemperatureRecord', 'Delta'), ('SleepSessionRecord', 'Stage'), ('SleepSessionRecord', 'StageType')]:
    owner = 'android/health/connect/datatypes/' + outer
    VALUE_CLASSES['health_units'].update((owner, owner + '$' + nested))
VALUE_CLASSES['float_geometry'] = VALUE_CLASSES['graphics_geometry'] | {
    'android/graphics/PointF', 'android/graphics/RectF', 'android/graphics/ColorMatrix',
    'android/util/Half', 'libcore/util/FP16',
    'android/graphics/Matrix44', 'android/opengl/Matrix', 'android/opengl/Matrix$1', 'com/android/internal/util/FastMath'}
ANDROID_CLASSES = ('framework', 'camera', 'versions', *TEXT_FIXTURES, *VALUE_CLASSES, 'framework_dispatch')


def check_source_fixtures(suite, probes, artifacts):
    rows = [[name, probe['ids'], artifacts.get(name + '.java'), probe['output']]
            for name, probe in probes.items()]
    if sha256(encode(rows)).hexdigest() != SOURCE_FIXTURES[suite]:
        raise ValueError('Unexpected Android source fixture for ' + suite)
    classes = {key for key in artifacts if key.startswith(('classes/android/', 'patch/'))}
    if suite in TEXT_FIXTURES:
        caller, _, _, dependencies = TEXT_FIXTURES[suite]
        expected = {'classes/android/text/' + name + '.class' for name in dependencies}
        if classes != expected or artifacts.get(f'aosp/{caller}.java') != artifacts[caller + '.java']:
            raise ValueError('Unexpected Android TextUtils dependencies or caller')
    if suite in VALUE_CLASSES:
        classes.update(key for key in artifacts if key.startswith('classes/com/'))
        if suite in ('spans', 'float_geometry'):
            classes.update(key for key in artifacts if key.startswith('classes/libcore/'))
        if suite == 'spans':
            if artifacts.get('aosp/SpanSelection.java') != artifacts.get('SpanSelection.java'):
                raise ValueError('Unexpected Android span caller')
        if classes != {'classes/' + name + '.class' for name in VALUE_CLASSES[suite]}:
            raise ValueError('Unexpected Android value class dependencies')
    if suite == 'versions' and classes != {'classes/' + versions.OWNER + '.class'}:
        raise ValueError('Unexpected Android ICU version dependencies')
    if suite == 'camera' and any(not key.startswith('classes/' + camera_keys.PACKAGE) for key in classes):
        raise ValueError('Unexpected Android camera dependency')


def check(report, inventory, suite):
    profiles = {'framework': 'android-37.0', 'camera': 'android-37.0-source', 'libcore': 'android-37.0-source',
                'libraries': 'android-37.0-source', 'utilities': 'android-37.0-source',
                'types': 'android-37.0-source', 'exceptions': 'android-37.0-source', 'collections': 'android-37.0-source',
                'data': 'android-37.0-source', 'archives': 'android-37.0-source', 'fields': 'android-37.0-source',
                'arithmetic': 'android-37.0-source', 'streams': 'android-37.0-source', 'blocks': 'android-37.0-source'}
    profiles.update(dispatch='android-37.0', boot_dispatch='android-37.0-source', xml_dispatch='android-37.0-source')
    profiles.update(framework_dispatch='android-37.0-source', versions='android-37.0-source')
    profiles.update(dict.fromkeys((*TEXT_FIXTURES, *VALUE_CLASSES), 'android-37.0-source'))
    profiles.update({key: 'android-37.0-source' for key in RELOCATED})
    source = None if suite == 'dispatch' else reference.SHA256
    if (report['suite'] != suite or report['profile'] != profiles[suite] or
            report.get('source_sha256') != source or report['warmups'] != 1 or
            report['sdk_sha256'] != reference.sdk.load_pin()['sha256'] or
            not all(report[key] is True for key in ('artifacts_stable', 'imports_stable',
                                                   'validated_before_and_after_freeze'))):
        raise ValueError('Invalid SDK capture or reference pin')
    if suite == "libraries" and report.get("modules") != list(LIBRARIES):
        raise ValueError("Unexpected Android library modules")
    if suite in ('utilities', 'streams', 'archives', 'data', *RELOCATED, 'blocks', 'collections', 'types') and report.get('modules') != ['java.base']:
        raise ValueError('Unexpected Android base module')
    probes = report['probes']
    if not probes or set(probes) != set(report['samples_ns']) or set(probes) != set(report['median_ns']):
        raise ValueError('Incomplete batch evidence')
    if suite == 'framework' and set(probes) != set(reference.PROBES):
        raise ValueError('Unexpected framework probes')
    ids = set()
    artifacts = report['artifacts']
    required = {'compiler', 'runner', 'worker', 'native_runtime', 'aosp/measure.ts', 'aosp/reference.py'}
    if suite == 'collections':
        if any(key.startswith(('patch/dalvik/', 'patch/android/')) for key in artifacts):
            raise ValueError('Compile-only Android dependencies in runtime')
    if suite == 'exceptions':
        required.add('java/throwables.tsv')
        if report.get('modules') != libcore.EXCEPTION_MODULES:
            raise ValueError('Unexpected exception modules')
        expected = libcore.exception_ids(inventory)
        if {key for probe in probes.values() for key in probe['ids']} != expected:
            raise ValueError('Unexpected Android exception constructors')
        if 'patch/java.base/java/lang/Throwable.class' in artifacts:
            raise ValueError('Bootstrap Throwable replaced')
    if suite == 'arithmetic':
        required.update(('aosp/arithmetic.py', 'java/mathCalls.ts', 'patch/' + arithmetic.ANNOTATION + '.class'))
        if any('patch/' + owner + '.class' in artifacts for owner in arithmetic.OWNERS):
            raise ValueError('Bootstrap math class replaced')
        if {name: len(probe['ids']) for name, probe in probes.items()} != {'Arithmetic0': 80, 'Arithmetic80': 69}:
            raise ValueError('Incomplete arithmetic batches')
    if suite in ('boxed', 'heap_buffers'):
        module = RELOCATED[suite]
        prefix, total = ('Boxed', 164) if suite == 'boxed' else ('HeapBuffers', 340)
        expected = {prefix + str(i): min(80, total - i) for i in range(0, total, 80)}
        if {name: len(probe['ids']) for name, probe in probes.items()} != expected:
            raise ValueError(f'Incomplete {suite} batches')
        required.add(f'aosp/{suite}.py')
        required.update(('java/buffers.ts', 'java/nioViews.ts') if suite == 'heap_buffers' else ('java/wrappers.ts',))
        if any('patch/' + owner + '.class' in artifacts for owner in module.OWNERS):
            raise ValueError('Bootstrap class replaced')
    if suite == 'data':
        required.update(('java/properties.ts', 'java/archives.ts'))
        required.update('patch/' + owner + '.class' for owner in libcore.DATA_SUPPORT)
        owners = Counter(key.split('#')[0] for probe in probes.values() for key in probe['ids'])
        if (set(probes) != {'Libcore0'} or owners != {'java/util/Properties': 32, 'java/util/zip/CRC32C': 6} or
                any('(' not in key for key in probes['Libcore0']['ids'])):
            raise ValueError('Unexpected Android properties and checksum methods')
    if suite == 'archives':
        required.update('patch/' + owner + '.class' for owner in libcore.ARCHIVE_SUPPORT)
        if {k.split('#')[0] for probe in probes.values() for k in probe['ids']} != set(libcore.ARCHIVE_OWNERS):
            raise ValueError('Unexpected Android archive owners')
    if suite == 'streams':
        required.update('patch/' + owner + '.class' for owner in STREAM_SUPPORT + ['libcore/io/IoUtils'])
    if suite == 'utilities':
        required.update(('patch/arrays/jdk/internal/util/AndroidArraysSupport.class',
                         'patch/arrays/java/lang/AndroidStringUTF16.class'))
        if any(key.startswith(('patch/arrays/dalvik/', 'patch/arrays/android/')) for key in artifacts):
            raise ValueError('Compile-only Android dependencies in runtime')
    if suite == 'camera':
        required.add('aosp/camera_keys.py')
        required.update('classes/' + owner + '.class' for owner in
                        (camera_keys.NATIVE + '$Key', camera_keys.TYPES, camera_keys.NATIVE))
        required.update('classes/' + camera_keys.PACKAGE + owner + '$Key.class' for owner in camera_keys.KEYS)
        if artifacts.get('android.jar') != report['sdk_sha256']:
            raise ValueError('Camera SDK pin mismatch')
        check_source_fixtures(suite, probes, artifacts)
    elif suite in VALUE_CLASSES:
        required.update(('aosp/value_classes.py', f'aosp/{suite}.py'))
        if suite == 'float_geometry':
            required.add('aosp/graphics_geometry.py')
        required.update('classes/' + name + '.class' for name in VALUE_CLASSES[suite])
        check_source_fixtures(suite, probes, artifacts)
    elif suite in TEXT_FIXTURES:
        caller, _, _, dependencies = TEXT_FIXTURES[suite]
        required.update(('aosp/text_utils.py', f'aosp/{caller}.java'))
        required.update(f'classes/android/text/{name}.class' for name in dependencies)
        if suite == 'text_utils':
            required.update(('classes/libcore/util/EmptyArray.class', 'classes/com/android/internal/util/ArrayUtils.class',
                             'classes/dalvik/system/VMRuntime.class'))
        check_source_fixtures(suite, probes, artifacts)
    elif suite == 'versions':
        required.add('aosp/versions.py')
        check_source_fixtures(suite, probes, artifacts)
    elif suite == 'blocks':
        required.update(('aosp/blocks.py', 'patch/' + blocks.SUBSET + '.class',
                         'classes/android/icu/lang/UCharacter.class'))
        if 'patch/java/lang/Character.class' in artifacts:
            raise ValueError('Bootstrap Character replaced')
        expected = {}
        for owner, label, size in [(blocks.BLOCK, 'Blocks', 339), (blocks.ICU, 'IcuBlocks', 350)]:
            keys = sorted((key for key in inventory if key.startswith(owner + '#') and key.endswith(':L' + owner + ';')),
                          key=lambda key: key.split(':')[0])
            if len(keys) != size:
                raise ValueError('Incomplete Unicode block inventory')
            for start in range(0, size, 96):
                expected[label + str(start)] = keys[start:start + 96]
        expected['BlockMethods'] = blocks.METHODS
        if {name: probe['ids'] for name, probe in probes.items()} != expected:
            raise ValueError('Unexpected Unicode block fields or methods')
    elif suite == 'types':
        required.update(('aosp/boot_types.py', 'java-types/java_types.py', 'java-types/bootstrap.py'))
        required.update('patch/' + name + '.class' for name in boot_types.SUPPORT)
        expected = ''.join(f'{i}:true\n' for i in range(len(boot_types.OWNERS)))
        if probes != {boot_types.NAME: dict(ids=boot_types.OWNERS, output=expected)}:
            raise ValueError('Unexpected Android type identities')
    elif suite == 'fields':
        required.update(('aosp/object_fields.py', 'java/descriptors.ts', 'java/descriptors.tsv'))
        if report.get('modules') != list(object_fields.MODULES):
            raise ValueError('Unexpected Android field modules')
        if any('patch/java.base/' + name + '.class' in artifacts for name in object_fields.NESTED):
            raise ValueError('Temporary enclosing formatter at runtime')
        expected = object_fields.batches(object_fields.field_ids(inventory))
        if {name: probe['ids'] for name, probe in probes.items()} != expected:
            raise ValueError('Unexpected Android object fields')
    elif suite in DISPATCH:
        check_dispatch(report, suite, required)
    elif suite != 'framework':
        required.update(('aosp/libcore.py', 'aosp/orders.py'))
    for name, probe in probes.items():
        keys = probe['ids']
        count, lines = reference.PROBES[name] if suite == 'framework' else (len(keys), len(keys))
        if suite in TEXT_FIXTURES:
            _, count, lines, _ = TEXT_FIXTURES[suite]
        if not keys or len(keys) != count or len(probe['output'].splitlines()) != lines:
            raise ValueError(f'Invalid output count for {name}')
        required.update((name + '.java', name + '.zx', name + '.native', 'classes/' + name + '.class'))
        if suite in RELOCATED:
            required.update(('sdk/' + name + '.class', 'reference/' + name + '.java'))
        for key in keys:
            owner = key.split('#')[0]
            if key not in inventory or key in ids or (suite not in ('blocks', 'dispatch') and
                    owner.startswith('android/') != (suite in ANDROID_CLASSES)):
                raise ValueError(f'Unexpected or duplicate SDK ID {key}')
            if suite == 'collections' and (owner not in libcore.COLLECTION_OWNERS or '#sort(' in key):
                raise ValueError(f'Unexpected collection method {key}')
            if suite == 'streams' and owner not in STREAM_OWNERS:
                raise ValueError(f'Unexpected Android stream owner {owner}')
            if suite == 'utilities' and owner not in UTILITY_OWNERS:
                raise ValueError(f'Unexpected Android utility owner {owner}')
            ids.add(key)
            prefix = 'classes/' if suite in ANDROID_CLASSES or owner == blocks.ICU else 'patch/'
            if suite == 'dispatch':
                # Android and shared interfaces come directly from the pinned
                # jar. Java interfaces need individual module patches.
                if not owner.startswith('java/'):
                    continue
                prefix = ('classes/isolated-modules/' if owner == 'java/lang/Iterable'
                          else 'classes/modules/') + site_android.type_module(owner) + '/'
            if suite == 'utilities':
                arrays = owner == 'java/util/Arrays'
                if arrays != name.startswith('ArrayProbe'):
                    raise ValueError('Incorrect utility patch for probe')
                prefix += 'arrays/' if arrays else 'utilities/'
            if suite == 'exceptions':
                prefix += libcore.exception_module(owner) + '/'
            if suite == 'fields':
                prefix += object_fields.MODULE[owner] + '/'
            if suite == 'libraries':
                prefix += LIBRARY_MODULE[owner] + '/'
            if suite in RELOCATED:
                module = RELOCATED[suite]
                if owner not in module.OWNERS or '(' not in key:
                    raise ValueError(f'Unexpected {suite} method')
                owner = module.relocate(owner)
            required.add(prefix + owner + '.class')
        samples = report['samples_ns'][name]
        if (set(samples) != set(site_android.EXECUTORS) or
                any(len(values) != 9 or any(type(n) is not int or n <= 0 for n in values)
                    for values in samples.values()) or
                report['median_ns'][name] != {k: median(v) for k, v in samples.items()}):
            raise ValueError(f'Invalid timing samples for {name}')
    hashes = [artifacts.get(key, '') for key in required]
    hashes.extend([report['capture_sha256'], report['frozen_imports_sha256']])
    if any(not re.fullmatch('[0-9a-f]{64}', digest) for digest in hashes):
        raise ValueError('Missing measurement hashes')
    expected = sha256(encode([probe['output'] for probe in probes.values()])).hexdigest()
    if artifacts['reference'] != expected or len(ids) != report['verified']:
        raise ValueError('Reference or ID count mismatch')
    return ids


def summary(paths):
    base = site_android.read_report()
    site_android.benchmark_table(base, json.loads(site_android.BENCHMARK.read_text()))
    inventory = {row['id']: row['kind'] for row in base['results']}
    passed = {row['id'] for row in base['results'] if row['status'] == 'pass'}
    captures = {'sdk': dict(count=len(passed), sha256=base['measurement']['capture_sha256'])}
    for path in paths:
        report = json.loads(path.read_text())
        suite = report['suite']
        if suite in captures:
            raise ValueError(f'Repeated capture {suite}')
        ids = check(report, inventory, suite)
        captures[suite] = dict(count=len(ids), additional=len(ids - passed),
                               kinds=Counter(inventory[key] for key in ids), sha256=report['capture_sha256'])
        passed.update(ids)
    pending = Counter(kind for key, kind in inventory.items() if key not in passed)
    return dict(captures=captures, distinct=len(passed), total=len(inventory),
                remaining=len(inventory) - len(passed), remaining_by_kind=pending,
                percent=round(100 * len(passed) / len(inventory), 3))


if __name__ == '__main__':
    print(json.dumps(summary(map(Path, sys.argv[1:])), indent=2))
