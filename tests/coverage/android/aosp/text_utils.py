"""Run API 37 TextUtils callers against independent pinned Android sources."""
from pathlib import Path
import json
import os
import re
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from reference import ARCHIVE, SHA256, PUBLIC_STATIC, linkage, sdk

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
OWNER = 'android/text/TextUtils'
NAME = 'TextOperations'
CLASSIFICATION = 'TextClassification'
# The original methods reuse a temporary char[] in the platform process.
# Prime it through Android's own recycle method. Any unexpected attempt to
# allocate through ART's native VMRuntime must fail on this host.
LAUNCHER = '''package android.text;
public class RunText {
    public static void main(String[] args) throws Exception {
        TextUtils.recycle(new char[1000]);
        Class.forName(args[0]).getMethod("main", String[].class).invoke(null, (Object) new String[0]);
    }
}'''


def sources(archive, root, classification):
    def extract(owner, *spans):
        lines = archive.read('src/' + owner + '.java').decode().splitlines(keepends=True)
        return ''.join(''.join(lines[first-1:last]) for first, last in spans)

    if classification:
        body = extract(OWNER, (1805, 1821), (1831, 1840), (1845, 1854), (1884, 1885),
                       (1892, 1893), (1900, 1901), (1920, 2007))
        flags = extract('android/text/InputType', (110, 110), (119, 119), (130, 130))
        files = {
            'TextUtils': 'package android.text; public class TextUtils {\n' + body + '}\n',
            'InputType': 'package android.text; public interface InputType {\n' + flags + '}\n',
        }
    else:
        body = extract(OWNER, (150, 357), (415, 427), (438, 450), (470, 476),
                       (495, 501), (595, 597), (632, 646), (656, 670),
                       (1691, 1712), (1719, 1749), (2617, 2619))
        files = {
            'TextUtils': 'package android.text; import com.android.internal.util.ArrayUtils;\n'
                         'import java.util.Iterator; import java.util.regex.Pattern; import libcore.util.EmptyArray;\n'
                         'public class TextUtils {\n' + body.replace('@Nullable ', '').replace('@NonNull ', '') + '}\n',
            'EmptyArray': 'package libcore.util; public final class EmptyArray {\n' +
                          extract('libcore/util/EmptyArray', (79, 79)).replace('@NonNull ', '') + '}\n',
            'GetChars': archive.read('src/android/text/GetChars.java').decode().replace(
                '@android.ravenwood.annotation.RavenwoodKeepWholeClass', ''),
            'ArrayUtils': 'package com.android.internal.util; import dalvik.system.VMRuntime;\n'
                          'public class ArrayUtils {\n' + extract('com/android/internal/util/ArrayUtils', (61, 63)) + '}\n',
            'VMRuntime': 'package dalvik.system; public class VMRuntime {\n' +
                         extract('dalvik/system/VMRuntime', (60, 60), (251, 253), (630, 630)) + '}\n',
            'RunText': LAUNCHER,
        }
    for name, body in files.items():
        path = root / (name + '.java')
        path.write_text(body)
        yield path


def declarations(data):
    _, owner, _, methods = sdk.parse_class(data, OWNER + '.class')
    if owner != OWNER:
        raise ValueError('Wrong Android TextUtils class')
    return {linkage.symbol(owner, name.decode(), desc.decode(), False) for flags, name, desc in methods
            if flags & PUBLIC_STATIC == PUBLIC_STATIC and not flags & sdk.ACC_SYNTHETIC}


def main_calls(path):
    """Only the straight-line main body can contribute coverage, never a dead helper."""
    bytecode = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-c', '-p', path], text=True)
    main = bytecode.split('public static void main(java.lang.String[]);', 1)[1].split('\n\n', 1)[0]
    ops = re.findall(r'^\s*\d+: (\w+)', main, re.M)
    if (not ops or ops[-1] != 'return' or 'Exception table:' in main or
            any(op.startswith(('if', 'goto', 'jsr')) or op.endswith(('return', 'switch')) or
                op in ('athrow', 'ret') for op in ops[:-1])):
        raise ValueError('TextUtils measurement requires straight-line main')
    return [linkage.symbol(OWNER, method, descriptor, False) for method, descriptor in
            re.findall(r'invokestatic +#\d+ +// Method android/text/TextUtils\.(\w+):(\S+)', main)]


def reference(root, caller=HERE / (NAME + '.java'), *, classification=False):
    measured = caller.stem in (NAME, CLASSIFICATION)
    classification = classification or caller.stem == CLASSIFICATION
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(ARCHIVE) != SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    classes = root / 'classes'
    javac = ['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-d', classes]
    with ZipFile(ARCHIVE) as archive, ZipFile(jar) as platform:
        api = declarations(platform.read(OWNER + '.class'))
        subprocess.run([*javac, *sources(archive, root, classification)], check=True)
    subprocess.run([*javac, '-source', '8', '-target', '8', '-Xlint:none', '-bootclasspath', jar,
                    '-classpath', jar, caller], check=True)
    refs = {linkage.symbol(*ref) for ref in linkage.references((classes / (caller.stem + '.class')).read_bytes())
            if ref[0].startswith('android/')}
    implementation = declarations((classes / (OWNER + '.class')).read_bytes())
    if not refs or not refs <= api & implementation or (measured and refs != implementation):
        raise ValueError('Unexpected TextUtils call sites or missing implementations')
    if measured:
        calls = main_calls(classes / (caller.stem + '.class'))
        if set(calls) != refs:
            raise ValueError('Unexecuted TextUtils method reference')
    launcher = [] if classification else ['android.text.RunText']
    log = root / 'origin.log'
    output = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', f'-Xlog:class+load=info:file={log}',
                                      '-cp', classes, *launcher, caller.stem], timeout=20)
    loaded = log.read_text().splitlines()
    origin = ' android.text.TextUtils source: ' + classes.as_uri().replace('file:///', 'file:/') + '/'
    if not any(line.endswith(origin) for line in loaded) or any(' dalvik.system.VMRuntime ' in line for line in loaded):
        raise ValueError('Unexpected TextUtils source or ART dependency')
    if measured and len(calls) != len(output.splitlines()):
        raise ValueError('Expected one observation per TextUtils invocation')
    return sorted(refs), output


def compile_image(root, caller, profile='android-37.0-source'):
    image = root / (caller.stem + '.zx')
    subprocess.run([ROOT / 'build/ziran-compile', 'source', caller, '-o', image],
                   env=dict(os.environ, ZIRAN_JAVA_ENUM_SDK=profile, ZIRAN_ROOT=str(ROOT)), check=True)
    return image


def run_image(image):
    return subprocess.check_output([ROOT / 'build/ziran-run', image], timeout=20)


def prepare(directory, name=NAME):
    ids, output = reference(directory, HERE / (name + '.java'))
    return dict(source_sha256=SHA256, sdk_sha256=sdk.load_pin()['sha256'],
                probes={name: dict(ids=ids, output=output.decode())})


if __name__ == '__main__' and sys.argv[1:] and sys.argv[1] != '--reference':
    name = CLASSIFICATION if sys.argv[2:] == ['text_classification'] else NAME
    print(json.dumps(prepare(Path(sys.argv[1]).resolve(), name)))
elif __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        directory = Path(tmp).resolve()
        keys, output = reference(directory)
        if sys.argv[1:] == ['--reference']:
            print(output.decode(), end='')
        else:
            actual = run_image(compile_image(directory, HERE / (NAME + '.java')))
            if actual != output:
                raise ValueError(f'ZX output {actual!r} differs from Android {output!r}')
        print(len(keys), 'distinct SDK methods,', len(output.splitlines()), 'observations')
