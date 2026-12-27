"""Check Sleep's document access against the Kotlin JVM and AndroidX composePaths."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

SOURCE = Path(__file__).with_name('UriAccess.kt')
URI = 'Landroid/net/Uri;'
STRING = 'Ljava/lang/String;'
RESOLVER = 'android/content/ContentResolver'
DOCUMENTS = 'android/provider/DocumentsContract'
QUERY = f'{RESOLVER}.query:({URI}[{STRING}{STRING}[{STRING}{STRING})Landroid/database/Cursor;'
GRANTS = f'{RESOLVER}.getPersistedUriPermissions:()Ljava/util/List;'
GET_URI = f'android/content/UriPermission.getUri:(){URI}'
INPUT = f'{RESOLVER}.openInputStream:({URI})Ljava/io/InputStream;'
OUTPUT = f'{RESOLVER}.openOutputStream:({URI}{STRING})Ljava/io/OutputStream;'
INVOKE = 'kotlin/jvm/functions/Function1.invoke:(Ljava/lang/Object;)Ljava/lang/Object;'


def verify_invalid(compiler, directory):
    cases = (
        ('resolver.takePersistableUriPermission(uri, true)', 'ARGUMENT_TYPE_MISMATCH'),
        ('resolver.releasePersistableUriPermission("tree", 3)', 'ARGUMENT_TYPE_MISMATCH'),
        ('val grants: List<android.net.Uri> = resolver.persistedUriPermissions', 'INITIALIZER_TYPE_MISMATCH'),
        ('val output: java.io.OutputStream = resolver.openInputStream(uri)', 'INITIALIZER_TYPE_MISMATCH'),
        ('resolver.openOutputStream(uri, 1)', 'ARGUMENT_TYPE_MISMATCH'),
        ('DocumentsContract.buildDocumentUriUsingTree(uri, uri)', 'ARGUMENT_TYPE_MISMATCH'),
        ('DocumentsContract.createDocument(resolver, uri, "text/plain", uri)', 'ARGUMENT_TYPE_MISMATCH'),
    )
    lines = ['import android.provider.DocumentsContract',
             'fun invalid(resolver: android.content.ContentResolver, uri: android.net.Uri) {']
    expected = []
    for statement, diagnostic in cases:
        lines.append('    ' + statement)
        expected.append((len(lines), diagnostic))
    invalid = directory / 'InvalidUri.kt'
    invalid.write_text('\n'.join([*lines, '}']) + '\n')
    result = subprocess.run([*compiler, invalid], capture_output=True, text=True, timeout=120)
    errors = [(int(line), name) for line, name in re.findall(
        r'InvalidUri\.kt:(\d+):\d+: error: \[(\w+)\]', result.stderr)]
    if result.returncode != 1 or errors != expected or result.stderr.count('error:') != len(expected):
        raise ValueError(f'expected {expected}, got {errors}\n{result.stderr}')


def expect(code, method, *operations):
    body, = [block for block in code.split('\n\n') if block and f' {method}(' in block.splitlines()[0] and 'java.lang.Object);' not in block.splitlines()[0]]
    lines = iter(body.splitlines())
    for operation in operations:
        if not any(line.rstrip().endswith(operation) for line in lines):
            raise ValueError(f'{method} missing or out of order: {operation}\n{body}')


def verify_bytecode(code, picker):
    expect(code, 'folderDocument', f'{DOCUMENTS}.getTreeDocumentId:({URI}){STRING}',
           f'{DOCUMENTS}.buildDocumentUriUsingTree:({URI}{STRING}){URI}')
    equal = 'kotlin/jvm/internal/Intrinsics.areEqual:(Ljava/lang/Object;Ljava/lang/Object;)Z'
    expect(code, 'hasAccess', GRANTS, GET_URI, equal, 'android/content/UriPermission.isReadPermission:()Z',
           'android/content/UriPermission.isWritePermission:()Z')
    expect(code, 'releaseTree', GRANTS, GET_URI, equal, 'iconst_3',
           f'{RESOLVER}.releasePersistableUriPermission:({URI}I)V')
    first = 'android/database/Cursor.moveToFirst:()Z'
    close = 'kotlin/io/CloseableKt.closeFinally:(Ljava/io/Closeable;Ljava/lang/Throwable;)V'
    folder = f'folderDocument:({URI}){URI}'
    access = f'hasAccess:(Landroid/content/Context;{URI})Z'
    label = f'displayName:(Landroid/content/Context;{URI}){STRING}'
    expect(code, 'displayName', 'String _display_name', QUERY, first,
           f'android/database/Cursor.getString:(I){STRING}', close)
    expect(code, 'enableTree', 'iconst_3', f'{RESOLVER}.takePersistableUriPermission:({URI}I)V',
           access, folder, 'String flags', QUERY, first, 'android/database/Cursor.getInt:(I)I',
           'bipush        8', 'iand', close, label, f'releaseTree:(Landroid/content/Context;{URI})V')
    expect(code, 'saveSnapshot', access, folder, 'String application/octet-stream',
           f'{DOCUMENTS}.createDocument:(L{RESOLVER};{URI}{STRING}{STRING}){URI}',
           'String w', OUTPUT, INVOKE, INPUT, INVOKE)
    expect(code, 'exportDiary', 'String wt', OUTPUT, INVOKE, INPUT, INVOKE)
    expect(code, 'restoreDiary', label, INPUT, 'kotlin/jvm/functions/Function2.invoke:(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;')
    expect(picker, 'createIntent',
           'androidx/activity/result/contract/ActivityResultContracts$OpenDocument.createIntent:'
           '(Landroid/content/Context;[Ljava/lang/String;)Landroid/content/Intent;',
           f'android/net/Uri.parse:({STRING}){URI}', 'String android.provider.extra.INITIAL_URI',
           f'UriAccessKt.access${folder}',
           f'android/content/Intent.putExtra:({STRING}Landroid/os/Parcelable;)Landroid/content/Intent;')


def verify(paths, directory):
    compiler = [
        'java', '-XX:ActiveProcessorCount=1', '-Xmx512m', '-cp', paths['compiler'],
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-jvm-target', '17', '-Xrender-internal-diagnostic-names',
        '-Xplugin=' + paths['plugin'], '-classpath', paths['libraries'], '-d', directory,
    ]
    verify_invalid(compiler, directory)
    subprocess.run([*compiler, SOURCE, SOURCE.with_name('DiaryStreams.kt')], check=True, timeout=120)
    result = subprocess.check_output([
        'java', '-XX:ActiveProcessorCount=1', '-Xmx128m', '-cp', f"{directory}:{paths['libraries']}",
        'probe.DiaryStreamsKt'], text=True, timeout=30)
    if result != 'Diary streams passed\n':
        raise ValueError(result)

    def disassemble(name):
        return subprocess.check_output(
            ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
             'probe.' + name], text=True, timeout=30)

    verify_bytecode(disassemble('UriAccessKt'), disassemble('PickSnapshot'))
    print('URI reference passed for persisted grants, tree queries, UTF-8 diary round trips, picker and 7 diagnostics')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as output:
        verify(json.loads(Path(sys.argv[1]).read_text()), Path(output))
