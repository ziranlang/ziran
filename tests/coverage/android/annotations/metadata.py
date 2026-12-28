"""Verify Java and Dalvik annotation access with the pinned SDK definitions."""

import os
from pathlib import Path
import sys
import tempfile

from annotation_checks import HERE, check_origins, compile_probe, execute, expected_calls, run

sys.path.insert(0, str(HERE.parent / 'java-types'))
import java_types

PROBE = 'MetadataProbe'
JAVA = ('java/lang/Deprecated', 'java/lang/annotation/Repeatable',
        'java/lang/annotation/Target', 'java/lang/annotation/Retention')
ENUMS = ('java/lang/annotation/ElementType', 'java/lang/annotation/RetentionPolicy')
DALVIK = ('dalvik/annotation/TestTarget', 'dalvik/annotation/TestTargetClass')
COUNTS = {'java/lang/annotation/Repeatable#value': 1, 'java/lang/annotation/Retention#value': 1,
          'dalvik/annotation/TestTargetClass#value': 1, 'dalvik/annotation/TestTarget#methodArgs': 3}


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
        check_origins(stream, dict.fromkeys(DALVIK, jar))
    run.verify(jar, pin)
    print(len(expected), 'Java and Dalvik methods passed on the reference JVM,', sum(expected.values()), 'calls')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='sdk-metadata-') as scratch:
        verify(Path(scratch))
