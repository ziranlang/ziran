"""Run javac processing and check SOURCE and CLASS retention independently."""

import os
from pathlib import Path
import re
import subprocess
import tempfile
import zipfile

from annotation_checks import HERE, check_calls, check_origins, execute, expected_calls, run

ANDROID = ('android/annotation/SuppressLint', 'android/annotation/TargetApi')
PATCHES = {'java/lang/SuppressWarnings': 'java.base',
           'javax/annotation/processing/Generated': 'java.compiler'}


def check_retention(code):
    # Only the two CLASS annotations survive, once per annotated element.
    body = code.partition('{\n')[2]
    if ('RuntimeVisibleAnnotations:' in body or 'java.lang.SuppressWarnings' in body or
            'javax.annotation.processing.Generated' in body):
        raise ValueError('Unexpected annotation retention')
    field, closing, owner = body.partition('\n}')
    if not closing:
        raise ValueError('Missing class metadata')
    for section, lint, target in [(field, '["UnusedResources"]', '28'),
                                  (owner, '["NewApi","WrongConstant"]', '37')]:
        values = re.findall(r'android\.annotation\.(\w+)\(\s*value=([^\n]+)', section)
        if (section.count('RuntimeInvisibleAnnotations:') != 1 or
                sorted(values) != [('SuppressLint', lint), ('TargetApi', target)]):
            raise ValueError('Missing or incorrect CLASS annotation values')


def verify(root):
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    run.verify(jar, pin)
    expected = expected_calls(jar, [*ANDROID, *PATCHES], {}, 6)
    origins = dict.fromkeys(ANDROID, jar)
    patches = []
    with zipfile.ZipFile(jar) as archive:
        for owner, module in PATCHES.items():
            target = root / module
            archive.extract(owner + '.class', target)
            origins[owner] = target
            patches.append(f'-J--patch-module={module}={target}')
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx128m', '-d', root]
    subprocess.run([*javac, '-proc:none', '--release', '21', '-cp', jar,
                    HERE / 'SourceProcessor.java'], cwd=root, check=True)
    check_calls(root, 'SourceProcessor', 'check', expected)
    command = [*javac, *patches, '-J-Xlog:class+load=info:file=origins.log:none',
               '-source', '8', '-target', '8', '-Xlint:-options', '-bootclasspath', jar,
               '-processorpath', os.pathsep.join(map(str, (root, jar))),
               '-processor', 'SourceProcessor', HERE / 'SourceFixture.java']
    execute(root, command, 'SourceProcessor', expected)
    with (root / 'origins.log').open() as stream:
        check_origins(stream, origins)
    with zipfile.ZipFile(jar) as archive:
        for owner, module in PATCHES.items():
            entry = owner + '.class'
            if (root / module / entry).read_bytes() != archive.read(entry):
                raise ValueError('Changed SDK annotation ' + owner)
    code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-J-Xmx96m', '-v',
                                    root / 'SourceFixture.class'], text=True, cwd=root)
    check_retention(code)
    run.verify(jar, pin)
    print(len(expected), 'annotation methods passed during processing,', sum(expected.values()), 'calls')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='sdk-source-annotations-') as scratch:
        verify(Path(scratch))
