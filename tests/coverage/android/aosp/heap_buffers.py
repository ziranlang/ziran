"""Exercise Android heap NIO and typed views without replacing the VM's bootstrap buffers."""
import json
from pathlib import Path
import re
import subprocess
import sys
from zipfile import ZipFile

import libcore
import reference
from reference import sdk

KINDS = ['Byte', 'Short', 'Int', 'Long', 'Float', 'Double', 'Char']
BUFFERS = [kind + 'Buffer' for kind in KINDS]
OWNERS = ['java/nio/' + name for name in BUFFERS + ['ByteOrder', 'Buffer']]
HELPERS = ['Buffer', 'BufferMismatch', 'StringCharBuffer', 'CharBufferSpliterator']
HEAP = ['Heap' + name for name in BUFFERS]
VIEWS = ['ByteBufferAs' + name for name in BUFFERS[1:]]
SUPPORT = ['libcore/io/Memory', 'dalvik/annotation/optimization/FastNative', 'libcore/api/IntraCoreApi', 'libcore/util/NonNull', 'android/compat/annotation/UnsupportedAppUsage', *libcore.ANNOTATIONS]
RENAME = re.compile(r'\b(' + '|'.join(BUFFERS + ['ByteOrder', 'Readable'] + HELPERS + HEAP + VIEWS) + r')\b')


def relocate(text):
    return RENAME.sub(r'Android\1', text)


def implementation(archive, name):
    entry = 'java/lang/Readable' if name == 'Readable' else 'java/nio/' + name
    text = archive.read('src/' + entry + '.java').decode()
    if name == 'Buffer':
        # The host owns JavaNioAccess. Do not register the Android service.
        text = text[:text.index('    static {\n        // setup access to this package in SharedSecrets')] + '}\n'
    elif name == 'CharBuffer':
        # CharSequence.getChars is absent from JDK 21.
        text = text.replace('    @Override\n    public void getChars(', '    public void getChars(')
    elif name == 'ByteBuffer':
        # Direct allocation requires ART's non-movable array allocator.
        start = text.index('    public static ByteBuffer allocateDirect(int capacity) {')
        text = text[:start] + text[text.index('\n    }', start) + 6:]
    elif name in VIEWS:
        # The source distinguishes DirectByteBuffer and HeapByteBuffer. Use
        # the buffer's own predicate so the direct class need not be linked.
        text = text.replace('bb instanceof DirectByteBuffer', 'bb.isDirect()')
    elif name == 'Readable':
        text = text.replace('package java.lang;', 'package java.nio;')
    return relocate(text)


def members(data, entry, *, implementation=False):
    _, owner, _, methods = sdk.parse_class(data, entry)
    if owner + '.class' != entry:
        raise ValueError('Unexpected buffer class ' + owner)
    exclude = 0x100 if implementation else sdk.ACC_BRIDGE | sdk.ACC_SYNTHETIC | 0x100
    return {(name.decode(), desc.decode()): flags for flags, name, desc in methods
            if flags & sdk.ACC_PUBLIC and not flags & exclude}


def compile_patch(directory, jar):
    src = directory / 'src'
    patch = directory / 'patch'
    root = src / 'java/nio'
    root.mkdir(parents=True)
    with ZipFile(reference.ARCHIVE) as archive:
        files = [archive.extract('src/' + name + '.java', directory) for name in SUPPORT]
        memory = src / 'libcore/io/Memory.java'
        memory.write_text(relocate(memory.read_text()))
        for name in BUFFERS + ['ByteOrder', 'Readable'] + HELPERS + HEAP + VIEWS:
            file = root / ('Android' + name + '.java')
            file.write_text(implementation(archive, name))
            files.append(file)
        subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx256m', '--patch-module',
                        'java.base=' + str(src), '-d', patch, *files], check=True)
    ids = {}
    with ZipFile(jar) as platform:
        for owner in OWNERS:
            entry = owner + '.class'
            actual = relocate(entry)
            api = members(platform.read(entry), entry)
            declared = members((patch / actual).read_bytes(), actual)
            heap = {}
            if owner.endswith('Buffer'):
                kind = 'IntBuffer' if owner == 'java/nio/Buffer' else owner.split('/')[-1]
                impl = 'java/nio/AndroidHeap' + kind + '.class'
                heap = members((patch / impl).read_bytes(), impl, implementation=True)
                if owner == 'java/nio/Buffer':
                    middle = 'java/nio/AndroidIntBuffer.class'
                    heap = {**members((patch / middle).read_bytes(), middle, implementation=True), **heap}
            for method, desc in api:
                key = method, relocate(desc)
                if key not in declared or (declared[key] & 0x400 and (key not in heap or heap[key] & 0x400)):
                    continue
                ids[libcore.signature(owner, method, desc)] = owner + '#' + method + desc
    return ids


def compile_callers(directory, dest, flags, probes, *, relocated=False):
    files = []
    for name in probes:
        source = directory / (name + '.java')
        if relocated:
            path = directory / 'reference' / source.name
            path.parent.mkdir(exist_ok=True)
            path.write_text(relocate(source.read_text()))
            source = path
        files.append(source)
    subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-J-Xmx192m', '-g:lines', *flags,
                    '-d', dest, *files], check=True)
    code = subprocess.check_output(['javap', '-J-XX:ActiveProcessorCount=1', '-c', '-l', '-classpath', dest,
                                    *probes], text=True)
    for name, probe in probes.items():
        body = code.split('public class ' + name + ' {')[1].split('public class ')[0]
        ids = probe['ids']
        libcore.verify_calls(body, list(map(relocate, ids)) if relocated else ids)



def cursor_cases():
    setup = 'var data=new int[]{9,6,3,0,7};Buffer b=java.nio.IntBuffer.wrap(data,1,3);'
    for api, expression in (
        ('array()', 'b.array()==data'),
        ('arrayOffset()', 'b.slice().arrayOffset()'),
        ('hasArray()', 'b.hasArray()'),
        ('isDirect()', 'b.isDirect()'),
        ('clear()', 'b.clear().remaining()'),
        ('flip()', 'b.flip().remaining()'),
        ('limit(int)', 'b.limit(3).remaining()'),
        ('position(int)', 'b.position(2).remaining()'),
        ('mark()', 'b.mark().position(3).reset().position()'),
        ('reset()', 'b.position(2).mark().position(4).reset().remaining()'),
        ('rewind()', 'b.rewind().remaining()'),
        ('slice()', 'b.slice().capacity()'),
        ('slice(int,int)', 'b.slice(2,1).arrayOffset()'),
        ('duplicate()', 'b.duplicate().position(3).remaining()+"/"+b.position()'),
    ):
        yield dict(api='java.nio.Buffer.' + api, setup=setup, expression=expression, batch=True)


def batches(ids, cases):
    selected = [(ids[t['api']], t) for t in [*cases, *cursor_cases()] if t.get('batch') and t.get('api') in ids]
    if not selected or len({key for key, _ in selected}) != len(selected):
        raise ValueError('Empty or duplicate buffer cases')
    probes = {}
    for start in range(0, len(selected), 80):
        group = selected[start:start + 80]
        name = f'HeapBuffers{start}'
        lines = []
        for key, case in group:
            expression = case['expression']
            if '#toString(' in key and expression == 'b.toString()':
                # Omit the relocated class name and observe the complete cursor state.
                expression = 'b.toString().substring(b.toString().indexOf("["))'
            setup = case.get('setup', '')
            if key.startswith('java/nio/Buffer#'):
                setup = setup.replace('var b=', 'Buffer b=')
            # A byte-backed CharBuffer.toString needs ART's native bulk copy.
            if key.startswith('java/nio/CharBuffer#toString('):
                setup = 'var a=java.nio.CharBuffer.allocate(4);a.put("abc");a.flip();a.get();'
            if key.startswith('java/nio/CharBuffer#isEmpty('):
                setup += 'boolean before=c.isEmpty();c.position(5);'
                expression = 'before+"/"+c.isEmpty()'
            if key.startswith('java/nio/LongBuffer#duplicate('):
                setup += 'var d=b.duplicate();d.position(2);'
                expression = 'd.get()==9007199254740991L'
            setup = setup.replace('b.position(3).mark().position(4).reset();', 'b.position(3);b.mark();b.position(4);b.reset();')
            setup = setup.replace('b.mark().position(4).reset();', 'b.mark();b.position(4);b.reset();')
            setup = setup.replace('b.mark().get();', 'b.mark();b.get();')
            setup = setup.replace('var a=b.duplicate().clear();', 'var a=b.duplicate();a.clear();')
            lines.append('{ ' + setup + ' System.out.println(' + expression + '); }')
        if any('\n' in line or '\r' in line for line in lines):
            raise ValueError('Expected one buffer observation per line')
        source = f'import java.nio.Buffer; public class {name} {{ public static void main(String[] args) {{\n'
        source += '\n'.join(lines) + '\n}}\n'
        probes[name] = dict(ids=[key for key, _ in group], source=source)
    return probes


def build(directory, cases):
    pin = sdk.load_pin()
    jar = sdk.resolve_jar(pin)
    if sdk.sha256_of(reference.ARCHIVE) != reference.SHA256 or sdk.sha256_of(jar) != pin['sha256']:
        raise ValueError('Android sources or platform jar differ from pin')
    ids = compile_patch(directory, jar)
    probes = batches(ids, cases)
    for name, probe in probes.items():
        (directory / (name + '.java')).write_text(probe.pop('source'))
    patch = directory / 'patch'
    classes = directory / 'classes'
    flags = ['--patch-module', 'java.base=' + str(patch)]
    module = directory / 'module-info.java'
    module.write_text('module java.base { }')
    compile_callers(directory, directory / 'sdk', ['--system', 'none', '-XDstringConcat=inline', '--patch-module', 'java.base=' + str(jar), module], probes)
    compile_callers(directory, classes, flags, probes, relocated=True)
    for name, probe in probes.items():
        log = directory / (name + '.log')
        output = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', *flags,
                                          f'-Xlog:class+load=info:file={log}', '-cp', classes, name],
                                         timeout=30, text=True)
        loaded = log.read_text().splitlines()
        owners = {key.split('#')[0] for key in probe['ids']}
        for line in loaded:
            match = re.search(r' (java\.nio\.Android\w+) source: ', line)
            if match and not line.endswith(' source: ' + str(patch)):
                raise ValueError('Unexpected heap implementation origin ' + match[1])
        for owner in owners:
            origin = ' ' + relocate(owner).replace('/', '.') + ' source: ' + str(patch)
            if not any(line.endswith(origin) for line in loaded):
                raise ValueError('Unexpected Android buffer origin ' + owner)
        if len(output.splitlines()) != len(probe['ids']):
            raise ValueError('Incorrect Android heap buffer results')
        probe['output'] = output
    return dict(source_sha256=reference.SHA256, sdk_sha256=pin['sha256'], probes=probes, modules=['java.base'])


if __name__ == '__main__':
    print(json.dumps(build(Path(sys.argv[1]).resolve(), json.load(sys.stdin))))
