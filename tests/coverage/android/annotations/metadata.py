"""Verify Java and Dalvik annotation access with the pinned SDK definitions."""

import os
from pathlib import Path
import sys
import tempfile
from urllib.parse import unquote, urlsplit

from runtime_annotations import HERE, compile_probe, execute, expected_calls, run

sys.path.insert(0, str(HERE.parent / 'java-types'))
import java_types

PROBE = 'MetadataProbe'
JAVA = ('java/lang/Deprecated', 'java/lang/annotation/Repeatable',
        'java/lang/annotation/Target', 'java/lang/annotation/Retention')
ENUMS = ('java/lang/annotation/ElementType', 'java/lang/annotation/RetentionPolicy')
DALVIK = ('dalvik/annotation/TestTarget', 'dalvik/annotation/TestTargetClass')
COUNTS = {'java/lang/annotation/Repeatable#value': 1, 'java/lang/annotation/Retention#value': 1,
          'dalvik/annotation/TestTargetClass#value': 1, 'dalvik/annotation/TestTarget#methodArgs': 3}


def check_origins(stream, jar):
    # Dalvik packages are outside java.base. Require the exact SDK jar as
    # the defining source, even if another classpath supplies the same names.
    wanted = {key.replace('/', '.') for key in DALVIK}
    loaded = set()
    for line in stream:
        name, _, source = line.rstrip().partition(' source: ')
        if name not in wanted:
            continue
        uri = urlsplit(source)
        if uri.scheme != 'file' or uri.netloc or Path(unquote(uri.path)).resolve() != jar.resolve():
            raise ValueError(f'Wrong SDK origin for {name}: {source}')
        loaded.add(name)
    if loaded != wanted:
        raise ValueError(f'Missing SDK origins: {wanted - loaded}')


def verify(root):
    pin = run.load_pin()
    jar, rows = java_types.prepare(root, [*JAVA, *ENUMS])
    run.verify(jar, pin)
    expected = expected_calls(jar, [*JAVA, *DALVIK], COUNTS, 9)
    compile_probe(root, jar, java_types.HERE / 'JavaTypeLoader.java', PROBE, expected)
    command = java_types.reference(root, jar, rows, PROBE)
    command[command.index('-cp') + 1] = os.pathsep.join(map(str, (jar, root)))
    command[1:1] = ['-XX:ActiveProcessorCount=1', '-Xmx96m', '-XX:-CreateCoredumpOnCrash',
                    '-Xlog:class+load=info:file=origins.log:none']
    execute(root, command, PROBE, expected)
    with (root / 'origins.log').open() as stream:
        check_origins(stream, jar)
    run.verify(jar, pin)
    print(len(expected), 'Java and Dalvik methods passed on the reference JVM,', sum(expected.values()), 'calls')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='sdk-metadata-') as scratch:
        verify(Path(scratch))
