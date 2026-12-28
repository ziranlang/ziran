"""Check SDK signatures against complete Android libcore classes loaded in patched JVM modules."""
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

import reference
import orders
from reference import sdk

TIME = ('DayOfWeek Duration Instant LocalDate LocalDateTime LocalTime Month MonthDay '
        'OffsetDateTime OffsetTime Period Year YearMonth ZonedDateTime').split()
UTIL = ('ArrayDeque ArrayList LinkedList Vector HashMap HashSet LinkedHashMap LinkedHashSet '
        'TreeMap TreeSet BitSet StringJoiner Optional OptionalLong OptionalInt OptionalDouble '
        'Objects Stack AbstractList AbstractCollection AbstractSet AbstractMap Spliterators '
        'IntSummaryStatistics DoubleSummaryStatistics LongSummaryStatistics').split()
OWNERS = ['java/time/' + name for name in TIME] + ['java/util/' + name for name in UTIL]
PACKAGES = {
    'java/util/concurrent': ('LinkedBlockingDeque ConcurrentLinkedDeque ConcurrentSkipListMap '
                             'ConcurrentHashMap LinkedTransferQueue ArrayBlockingQueue '
                             'LinkedBlockingQueue ConcurrentLinkedQueue ConcurrentSkipListSet '
                             'CopyOnWriteArraySet Semaphore CopyOnWriteArrayList CompletableFuture '
                             'CountDownLatch TimeUnit CyclicBarrier'),
    'java/util/concurrent/atomic': ('AtomicInteger AtomicLong AtomicIntegerArray '
                                    'AtomicLongArray AtomicReferenceArray LongAdder DoubleAdder'),
    'java/io': ('ByteArrayInputStream ByteArrayOutputStream CharArrayWriter CharArrayReader PushbackInputStream '
                'PushbackReader StringWriter StringReader DataOutputStream StreamTokenizer '
                'BufferedInputStream BufferedOutputStream BufferedReader BufferedWriter StringBufferInputStream'),
    'java/math': 'BigDecimal MathContext RoundingMode',
    'java/util': ('Hashtable Scanner StringTokenizer '
                  'SimpleTimeZone IdentityHashMap '
                  'Base64'),
    'java/util/zip': 'ZipEntry CheckedInputStream CheckedOutputStream',
    'java/util/concurrent/locks': 'ReentrantLock ReentrantReadWriteLock StampedLock LockSupport',
    'java/net': 'DatagramPacket Proxy URLEncoder URLDecoder',
    'java/text': 'ChoiceFormat StringCharacterIterator FieldPosition ParsePosition AttributedString',
    'java/time/temporal': 'ValueRange TemporalAdjusters TemporalQueries ChronoUnit',
    'java/time/chrono': 'MinguoDate ThaiBuddhistDate MinguoChronology ThaiBuddhistChronology IsoChronology',
}
OWNERS += [package + '/' + name for package, names in PACKAGES.items() for name in names.split()]
UTILITIES = {
    'java/util': 'Arrays',
    'java/util/concurrent': 'PriorityBlockingQueue Phaser',
    'java/util/concurrent/atomic': 'AtomicBoolean AtomicReference',
    'java/util/jar': 'Attributes',
    'java/io': 'PrintWriter',
    'java/net': 'HttpCookie',
    'java/time': 'Clock',
    'java/time/chrono': 'HijrahDate HijrahChronology',
    'java/time/zone': 'ZoneRules ZoneOffsetTransition ZoneOffsetTransitionRule',
}
FACTORIES = ['java/util/' + name for name in ('List', 'Set', 'Map', 'Comparator',
                                              'stream/IntStream', 'stream/DoubleStream', 'stream/LongStream')]
UTILITY_OWNERS = FACTORIES + [package + '/' + name for package, names in UTILITIES.items() for name in names.split()]
COLLECTION_OWNERS = ['java/util/Collections'] + ['java/time/chrono/' + name for name in (
    'Chronology', 'ChronoLocalDate', 'ChronoLocalDateTime', 'ChronoZonedDateTime', 'ChronoPeriod')]
UTILITY_SUPPORT = ['jdk/internal/invoke/MhUtil', 'libcore/net/http/HttpDate',
                   'android/compat/annotation/UnsupportedAppUsage']
ANNOTATIONS = ['dalvik/annotation/codegen/CovariantReturnType', 'android/annotation/SystemApi']
DATA_OWNERS = ['java/util/Properties', 'java/util/zip/CRC32C']
DATA_SUPPORT = ['java/util/XMLUtils']
# Android Properties depends on the Android XML helper in java.base. Its
# implementation imports JAXP types from java.xml, a separate host module.
DATA_OPTIONS = ['--add-modules', 'java.xml', '--add-reads', 'java.base=java.xml']
ARCHIVE_OWNERS = (
    'java/io/SequenceInputStream java/time/format/DecimalStyle java/util/jar/JarOutputStream '
    'java/util/zip/InflaterInputStream java/util/zip/ZipInputStream java/util/zip/GZIPInputStream '
    'java/util/zip/GZIPOutputStream').split()
ARCHIVE_SUPPORT = ['dalvik/system/ZipPathValidator', 'libcore/util/NonNull', 'libcore/api/IntraCoreApi']
STREAM_OWNERS = (
    'java/io/DataInputStream java/io/LineNumberReader java/io/LineNumberInputStream '
    'java/io/PipedInputStream java/io/PipedOutputStream java/io/PipedReader java/io/PipedWriter '
    'java/util/concurrent/atomic/DoubleAccumulator java/util/concurrent/atomic/LongAccumulator '
    'java/util/concurrent/atomic/AtomicStampedReference java/util/concurrent/atomic/AtomicMarkableReference '
    'java/util/zip/ZipOutputStream java/util/zip/DeflaterInputStream java/util/zip/DeflaterOutputStream '
    'java/util/jar/JarEntry java/util/jar/Manifest java/util/stream/StreamSupport '
    'java/nio/charset/CoderResult java/nio/charset/CharsetEncoder java/nio/charset/CharsetDecoder').split()
STREAM_SUPPORT = ANNOTATIONS + ['libcore/api/IntraCoreApi', 'java/io/BufferedReader', 'libcore/io/Memory',
                                'dalvik/annotation/optimization/FastNative', 'libcore/util/NonNull',
                                'jdk/internal/invoke/MhUtil', 'android/compat/annotation/UnsupportedAppUsage']
PRIMITIVES = dict(zip('ZBCSIJFD', 'boolean byte char short int long float double'.split()))


def signature(owner, name, desc):
    if name == '<init>':
        name = owner.rsplit('/', 1)[1]
    args = []
    for rank, code in re.findall(r'(\[*)(L[^;]+;|[ZBCSIJFD])', desc[1:desc.index(')')]):
        kind = PRIMITIVES[code] if len(code) == 1 else code[1:-1].replace('/', '.').replace('$', '.')
        args.append(kind + '[]' * len(rank))
    return owner.replace('/', '.') + '.' + name + '(' + ','.join(args) + ')'


def declarations(data, entry, static_only=False):
    # An invokeinterface instruction may dispatch to a host implementation.
    # Only invokestatic selects the patched factory body unconditionally.
    methods = sdk.parse_class(data, entry)[3]
    return {(name.decode(), desc.decode()) for flags, name, desc in methods
            if flags & sdk.ACC_PUBLIC and sdk.visible(flags) and (not static_only or flags & 0x0008)
            and not flags & (sdk.ACC_BRIDGE | 0x0400 | 0x0100)}


LIBRARIES = {
    'java.sql': {
        'java/sql': ('Date Time Timestamp DriverPropertyInfo DataTruncation BatchUpdateException '
                     'SQLException SQLWarning SQLClientInfoException SQLDataException SQLFeatureNotSupportedException '
                     'SQLIntegrityConstraintViolationException SQLInvalidAuthorizationSpecException '
                     'SQLNonTransientConnectionException SQLNonTransientException SQLRecoverableException '
                     'SQLSyntaxErrorException SQLTimeoutException SQLTransactionRollbackException '
                     'SQLTransientConnectionException SQLTransientException'),
    },
    'java.desktop': {
        'java/beans': 'PropertyChangeEvent IndexedPropertyChangeEvent PropertyChangeListenerProxy PropertyChangeSupport',
    },
    'java.xml': {
        'javax/xml/datatype': 'DatatypeConfigurationException',
        'javax/xml/namespace': 'QName',
        'javax/xml/parsers': 'FactoryConfigurationError ParserConfigurationException',
        'javax/xml/transform': 'TransformerConfigurationException TransformerException TransformerFactoryConfigurationError',
        'javax/xml/transform/dom': 'DOMResult DOMSource',
        'javax/xml/transform/sax': 'SAXResult SAXSource',
        'javax/xml/transform/stream': 'StreamResult StreamSource',
        'javax/xml/xpath': 'XPathException XPathExpressionException XPathFactoryConfigurationException XPathFunctionException',
        'org/xml/sax': 'HandlerBase InputSource SAXException SAXNotRecognizedException SAXNotSupportedException SAXParseException',
        'org/xml/sax/ext': 'Attributes2Impl DefaultHandler2 Locator2Impl',
        'org/xml/sax/helpers': ('AttributeListImpl AttributesImpl DefaultHandler LocatorImpl NamespaceSupport '
                                'ParserAdapter XMLFilterImpl XMLReaderAdapter'),
    },
}
LIBRARY_MODULE = {package + '/' + name: module for module, packages in LIBRARIES.items()
                  for package, names in packages.items() for name in names.split()}


EXCEPTION_MODULES = ['java.base', 'java.prefs']
THROWABLES = reference.ANDROID.parent / 'java/throwables.tsv'


def exception_module(owner):
    if owner.startswith('java/util/prefs/'):
        return 'java.prefs'
    if owner != 'java/lang/Throwable' and owner.startswith((
            'java/lang/', 'java/io/', 'java/net/', 'java/util/', 'java/time/', 'java/nio/',
            'java/security/', 'javax/crypto/', 'javax/net/', 'javax/security/')):
        return 'java.base'
    return None


def exception_ids(inventory):
    # The shared Java fixtures cover forwarding constructors. Restrict those
    # signatures to the Android surface and leave the VM's own Throwable intact.
    signatures = ['()V', '(Ljava/lang/String;)V', '(Ljava/lang/Throwable;)V',
                  '(Ljava/lang/String;Ljava/lang/Throwable;)V']
    result = set()
    for line in THROWABLES.read_text().splitlines():
        name, mask = line.split('\t')
        owner = name.replace('.', '/')
        if exception_module(owner):
            for bit, signature in enumerate(signatures):
                key = owner + '#<init>' + signature
                if int(mask) & (1 << bit) and key in inventory:
                    result.add(key)
    return result


def inventory(jar, patch, owners):
    ids = {}
    for owner in owners:
        entry = owner + '.class'
        platform = declarations(jar.read(entry), entry, owner in FACTORIES or owner in COLLECTION_OWNERS)
        implementation = declarations((patch / entry).read_bytes(), entry, owner in FACTORIES or owner in COLLECTION_OWNERS)
        for name, desc in platform & implementation:
            # The existing SDK enum suite owns these generated methods.
            if name in ('values', 'valueOf') and owner in ('java/time/Month', 'java/time/DayOfWeek',
                                                          'java/time/temporal/ChronoUnit',
                                                          'java/util/concurrent/TimeUnit', 'java/math/RoundingMode'):
                continue
            api = signature(owner, name, desc)
            if api in ids:
                raise ValueError(f'Ambiguous descriptor for {api}')
            ids[api] = owner + '#' + name + desc
    return ids


def verify_calls(bytecode, ids):
    # Exactly one source line per observation. Require the specific invocation
    # in its own block, even if a neighbouring case also uses that overload.
    main = bytecode.split('public static void main(')[1].split('\n  public ')[0]
    starts = [(int(offset), int(line)) for line, offset in
              re.findall(r'line (\d+): (\d+)', main)]
    calls = set()
    for offset, owner, name, desc in re.findall(
            r'(\d+):\s+invoke(?:virtual|static|interface|special)\s+.*?// (?:Interface)?Method ([\w/$]+)\."?(\w+|<init>)"?:(\S+)',
            main):
        line = max(pair for pair in starts if pair[0] <= int(offset))[1]
        calls.add((line, owner + '#' + name + desc))
    for line, key in enumerate(ids, 2):
        if (line, key) not in calls:
            raise ValueError(f'Missing direct invocation on line {line}: {key}')


def array_dependencies(archive, root):
    # javac needs the hidden Android compatibility APIs referenced by
    # Arrays.ArrayList.toArray(). They must never be linked at execution.
    for name in ('android/compat/Compatibility', 'android/compat/annotation/ChangeId',
                 'android/compat/annotation/EnabledSince', 'dalvik/annotation/compat/VersionCodes',
                 'libcore/api/IntraCoreApi', 'libcore/util/NonNull', 'android/annotation/SystemApi'):
        archive.extract('src/' + name + '.java', root)
    # The host JVM calls its own ArraysSupport during startup with a different ABI.
    # Isolate Android's helper and the two UTF-16 methods it uses by name.
    entry = 'src/java/lang/StringUTF16.java'
    lines = archive.read(entry).decode().splitlines()
    path = root / 'src/java/lang/AndroidStringUTF16.java'
    path.parent.mkdir(parents=True, exist_ok=True)
    body = '\n'.join(lines[63:69] + lines[86:89] + lines[1715:1717])
    path.write_text('package java.lang; public final class AndroidStringUTF16 {\n' + body + '\n}\n')
    files = [path]
    for name in ('java/util/Arrays', 'jdk/internal/util/ArraysSupport'):
        text = archive.read('src/' + name + '.java').decode()
        path = root / 'src' / (name.replace('ArraysSupport', 'AndroidArraysSupport') + '.java')
        path.parent.mkdir(parents=True, exist_ok=True)
        files.append(path)
        path.write_text(text.replace('ArraysSupport', 'AndroidArraysSupport').replace('StringUTF16', 'AndroidStringUTF16'))
    compile_only_vm(archive, root, [(418, 418), (426, 431), (447, 449), (484, 484)])
    return files


def compile_only_vm(archive, root, ranges):
    entry = 'src/dalvik/system/VMRuntime.java'
    lines = archive.read(entry).decode().splitlines()
    body = '\n'.join(line for start, end in ranges for line in lines[start - 1:end])
    path = root / entry
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('package dalvik.system; public final class VMRuntime {\n' + body + '\n}\n')


def build(directory, cases, suite='libcore'):
    if suite == 'utilities':
        # Loading time-zone services calls the Android list-view compatibility
        # path. Give Arrays and the other utilities independent java.base patches.
        result = build_patch(directory, cases, 'utilities')
        arrays = build_patch(directory, cases, 'arrays')
        result['probes'].update(arrays['probes'])
        return result
    if suite not in ('libcore', 'libraries', 'streams', 'archives', 'data', 'exceptions', 'collections'):
        raise ValueError(f'Unknown library suite {suite}')
    return build_patch(directory, cases, suite)


def build_patch(directory, cases, suite):
    libraries = suite == 'libraries'
    exceptions = suite == 'exceptions'
    split = libraries or exceptions
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    patch = directory / 'patch'
    classes = directory / 'classes'
    classes.mkdir(exist_ok=True)
    if suite in ('arrays', 'utilities'):
        patch /= suite
    modules = list(LIBRARIES) if libraries else ['java.base']
    if exceptions:
        modules = EXCEPTION_MODULES
        cases = [case for case in cases if case['id'].startswith('throwable-')]
    module = list(DATA_OPTIONS) if suite == 'data' else []
    ids = {}
    origins = {}
    with ZipFile(reference.ARCHIVE) as archive, ZipFile(jar) as platform:
        orders.check(archive)
        if exceptions:
            candidates = {row.split('\t')[0].replace('.', '/') for row in THROWABLES.read_text().splitlines()}
            entries = set(platform.namelist())
            source_entries = set(archive.namelist())
            candidates = sorted(owner for owner in candidates if owner + '.class' in entries
                                and 'src/' + owner + '.java' in source_entries)
        for target in modules:
            root = directory / target if split else directory
            dest = patch / target if split else patch
            owners = [k for k, v in LIBRARY_MODULE.items() if v == target] if libraries else OWNERS
            if exceptions:
                owners = [owner for owner in candidates if exception_module(owner) == target]
            sources = owners if split else owners + ANNOTATIONS
            if suite == 'collections':
                owners = sources = COLLECTION_OWNERS
                # Collections.sort reads the app's target SDK. Compile the actual
                # declarations, but keep VMRuntime out of the host patch.
                compile_only_vm(archive, root, [(60, 60), (221, 221), (225, 225), (251, 253), (477, 479)])
            if suite == 'data':
                owners = DATA_OWNERS
                sources = owners + DATA_SUPPORT
            if suite == 'archives':
                owners = ARCHIVE_OWNERS
                sources = owners + ARCHIVE_SUPPORT
            if suite == 'streams':
                owners = STREAM_OWNERS
                sources = owners + STREAM_SUPPORT
            if suite == 'utilities':
                owners = [owner for owner in UTILITY_OWNERS if owner != 'java/util/Arrays']
                sources = owners + UTILITY_SUPPORT
            if suite == 'arrays':
                owners = ['java/util/Arrays']
                sources = []
            if target == 'java.xml':
                sources = owners + ['android/compat/annotation/UnsupportedAppUsage', 'libcore/util/EmptyArray',
                                    'javax/xml/transform/stream/FilePathToURI', 'android/annotation/SystemApi',
                                    'dalvik/annotation/compat/VersionCodes', 'libcore/api/IntraCoreApi',
                                    'libcore/util/NonNull']
            files = [archive.extract('src/' + owner + '.java', root) for owner in sources]
            if suite == 'streams':
                # Pipes only need the interrupt helper. The rest of IoUtils uses Android OS services.
                entry = 'src/libcore/io/IoUtils.java'
                body = '\n'.join(archive.read(entry).decode().splitlines()[341:349])
                helper = root / entry
                helper.write_text('package libcore.io; import java.io.InterruptedIOException; '
                                  'public final class IoUtils {\n' + body + '\n}\n')
                files.append(helper)
            if suite == 'arrays':
                files.extend(array_dependencies(archive, root))
            options = ['-implicit:none'] if suite in ('arrays', 'collections') else []
            if suite == 'data':
                options = DATA_OPTIONS
            subprocess.run(['javac', *options, '--patch-module', target + '=' + str(root / 'src'), '-d', dest,
                            *files], check=True)
            if suite in ('arrays', 'collections') and any((dest / p).exists() for p in ('android', 'dalvik')):
                raise ValueError('Compile-only Android classes in base runtime')
            ids.update(inventory(platform, dest, owners))
            origins.update(dict.fromkeys(owners, dest))
            module.extend(['--patch-module', target + '=' + str(dest)])
    if suite == 'collections':
        cases = [case for case in cases if not (case.get('api') or '').startswith('java.util.Collections.sort(')]
    selected = [(ids[t['api']], t) for t in cases if t.get('batch') and t.get('api') in ids]
    if not selected or len(set(key for key, _ in selected)) != len(selected):
        raise ValueError('Empty or duplicated Android libcore fixtures')
    # Make the exact overload observable and use the declared Android return type.
    for key, test in selected:
        if key.startswith('java/util/Collections#binarySearch('):
            # Supply sorted synthetic input without invoking the target-SDK path.
            custom = 'Ljava/util/Comparator;' in key
            values = ['peach', 'lime', 'fig', 'ki'] if custom else ['fig', 'fig', 'lime', 'pear']
            test['setup'] = 'var a=new java.util.ArrayList<String>();' + ''.join(
                f'a.add("{value}");' for value in values)
            if custom:
                test['setup'] += 'java.util.Comparator<String> c=(x,y)->y.length()-x.length();'
        if key == "org/xml/sax/InputSource#<init>()V":
            test["expression"] = "new org.xml.sax.InputSource().getSystemId() == null"
        if key == "java/util/LongSummaryStatistics#accept(J)V":
            test["setup"] = "var a=new java.util.LongSummaryStatistics();a.accept(9L);a.accept(-4L);a.accept(6L);"
        if key == "java/time/LocalDate#getEra()Ljava/time/chrono/Era;":
            test["expression"] = "java.time.LocalDate.of(0,12,31).getEra().toString()"
    batches = {}
    for start in range(0, len(selected), 96):
        name = f'ArrayProbe{start}' if suite == 'arrays' else f'Libcore{start}'
        group = selected[start:start + 96]
        statements = ['{ ' + t.get('setup', '') + ' System.out.println(' + t['expression'] + '); }'
                      for _, t in group]
        if any('\n' in s or '\r' in s for s in statements):
            raise ValueError('A case must occupy a single line')
        source = f'public class {name} {{ public static void main(String[] args) {{\n'
        (directory / (name + '.java')).write_text(source + '\n'.join(statements) + '\n}}\n')
        batches[name] = dict(ids=[key for key, _ in group])
    subprocess.run(['javac', '-g:lines', *module, '-d', classes,
                    *(directory / (name + '.java') for name in batches)], check=True)
    disassembly = subprocess.check_output(['javap', '-c', '-l', '-classpath', classes, *batches]).decode()
    for name, batch in batches.items():
        verify_calls(disassembly.split('public class ' + name + ' {')[1].split('public class ')[0],
                     batch['ids'])
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', *module, f'-Xlog:class+load=info:file={log}',
                                          '-cp', classes, name], timeout=30).decode()
        loaded = log.read_text().splitlines()
        for owner in {key.split('#')[0] for key in batch['ids']}:
            prefix = ' ' + owner.replace('/', '.') + ' source: '
            origin = str(origins[owner])
            # Platform and bootstrap class loaders log file URLs and paths respectively.
            if not any(line.endswith((prefix + origin, prefix + 'file:' + origin + '/')) for line in loaded):
                raise ValueError(f'Missing Android class origin for {owner}')
        if len(output.splitlines()) != len(batch['ids']):
            raise ValueError(f'Wrong number of results from {name}')
        batch['output'] = output
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin["sha256"], probes=batches, modules=modules)


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve(), json.load(sys.stdin), *sys.argv[2:])))
