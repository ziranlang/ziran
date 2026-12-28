"""Check Android type identities whose SDK stubs cannot bootstrap the host JVM."""
import json
from pathlib import Path
import subprocess
import sys
from zipfile import ZipFile

import reference
from reference import sdk

sys.path.insert(0, str(reference.ANDROID / 'java-types'))
import java_types

PACKAGES = {
    'java/io': ('BufferedInputStream BufferedOutputStream BufferedWriter FilterInputStream FilterOutputStream '
                'InputStream ObjectStreamField OutputStream OutputStreamWriter Writer'),
    'java/lang': 'Exception Number Record RuntimePermission ThreadLocal Void',
    'java/lang/reflect': 'AnnotatedElement',
    'java/nio': 'ByteOrder',
    'java/nio/charset': 'CharsetEncoder CoderResult CodingErrorAction',
    'java/nio/charset/spi': 'CharsetProvider',
    'java/nio/file': 'Path Paths',
    'java/util': ('AbstractCollection AbstractList AbstractMap AbstractSet ArrayDeque ArrayList Collection '
                  'Dictionary HashMap HashSet Hashtable IdentityHashMap Iterator LinkedHashMap LinkedHashSet '
                  'List Map Objects Optional Set Spliterator Spliterators WeakHashMap'),
    'java/util/concurrent': 'ConcurrentHashMap$KeySetView ConcurrentHashMap CopyOnWriteArrayList',
    'java/util/concurrent/atomic': 'AtomicInteger',
    'java/util/concurrent/locks': ('AbstractOwnableSynchronizer AbstractQueuedSynchronizer$ConditionObject '
                                   'AbstractQueuedSynchronizer ReentrantLock ReentrantReadWriteLock$ReadLock '
                                   'ReentrantReadWriteLock$WriteLock ReentrantReadWriteLock'),
    'java/util/stream': 'Collectors StreamSupport',
}
OWNERS = sorted(package + '/' + name for package, names in PACKAGES.items() for name in names.split())
SUPPORT = ['libcore/reflect/AnnotatedElements', 'jdk/internal/RequiresIdentity', 'jdk/internal/invoke/MhUtil',
           'android/compat/annotation/UnsupportedAppUsage', 'dalvik/annotation/codegen/CovariantReturnType',
           'android/annotation/SystemApi']
NAME = 'BootTypes'


def modifiers(data, entry):
    info = {}
    access, owner, _, _ = sdk.parse_class(data, entry, type_info=info)
    if not sdk.visible(access) or info.get('binary_only'):
        raise ValueError(f'Expected a public type literal for {owner}')
    return info['modifiers']


def verify(output, loaded, patch):
    if output != ''.join(f'{index}:true\n' for index in range(len(OWNERS))):
        raise ValueError('Android type identity or modifiers differ')
    for owner in OWNERS:
        origin = ' ' + owner.replace('/', '.') + ' source: ' + str(patch)
        if not any(line.endswith(origin) for line in loaded):
            raise ValueError(f'Missing Android class origin for {owner}')


def build(directory):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    patch = directory / 'patch'
    classes = directory / 'classes'
    sources = {owner.split('$')[0] for owner in OWNERS}
    with ZipFile(reference.ARCHIVE) as archive:
        files = [archive.extract('src/' + owner + '.java', directory) for owner in sorted(sources.union(SUPPORT))]
    subprocess.run(['javac', '-Xlint:-removal', '--patch-module', 'java.base=' + str(directory / 'src'), '-d', patch, *files],
                   check=True)
    rows = []
    with ZipFile(jar) as platform:
        for owner in OWNERS:
            entry = owner + '.class'
            expected = modifiers(platform.read(entry), entry)
            if modifiers((patch / entry).read_bytes(), entry) != expected:
                raise ValueError(f'Android source and SDK modifiers differ for {owner}')
            rows.append(dict(id=owner, modifiers=expected))
    source = directory / (NAME + '.java')
    source.write_text(java_types.source(rows, NAME))
    subprocess.run(['javac', '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-classpath', jar, '-d', classes, source], check=True)
    log = directory / (NAME + '.log')
    output = subprocess.check_output(['java', '--patch-module', 'java.base=' + str(patch),
                                      f'-Xlog:class+load=info:file={log}', '-cp', classes, NAME], timeout=30).decode()
    verify(output, log.read_text().splitlines(), patch)
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], modules=['java.base'],
                probes={NAME: dict(ids=OWNERS, output=output)})


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve())))
