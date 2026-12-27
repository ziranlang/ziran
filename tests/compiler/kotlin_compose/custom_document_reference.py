"""Check Sleep's snapshot picker with the Kotlin compiler and Sleep's composePaths JSON."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

SOURCE = Path(__file__).with_name('CustomDocument.kt')


def verify_invalid(compiler, directory):
    # Keep the private contract in scope and check each diagnostic at its own line.
    lines = SOURCE.read_text().splitlines()
    expected = []

    def reject(statement, diagnostic):
        lines.append(statement)
        expected.append((len(lines), diagnostic))

    lines.append('private class BadPicker : ActivityResultContracts.OpenDocument() {')
    reject('    override fun createIntent(context: Context, input: String): Intent =',
           'NOTHING_TO_OVERRIDE')
    reject('        super.createIntent(context, input)', 'ARGUMENT_TYPE_MISMATCH')
    lines.extend(['}', '@Composable fun invalid(context: Context) {'])
    reject('    context.backupTree.folderDocument()', 'UNSAFE_CALL')
    lines.append('    val pick = rememberLauncherForActivityResult(PickSnapshot()) {')
    reject('        val required: Uri = it', 'INITIALIZER_TYPE_MISMATCH')
    lines.append('    }')
    reject('    pick.launch("*/*")', 'ARGUMENT_TYPE_MISMATCH')
    reject('    pick.launch(null)', 'NULL_FOR_NONNULL_TYPE')
    lines.append('}')
    invalid = directory / 'InvalidDocument.kt'
    invalid.write_text('\n'.join(lines) + '\n')
    result = subprocess.run([*compiler, invalid], capture_output=True, text=True, timeout=120)
    errors = [(int(line), name) for line, name in re.findall(
        r'InvalidDocument\.kt:(\d+):\d+: error: \[(\w+)\]', result.stderr)]
    if result.returncode != 1 or errors != expected or result.stderr.count('error:') != len(expected):
        raise ValueError(f'expected {expected}, got {errors}\n{result.stderr}')


def verify_bytecode(code):
    # Ignore constant pool indices, but keep instructions and their targets together.
    code = re.sub(r"ifnull +[0-9]+", "ifnull", code)
    methods = re.sub(r'#\d+(?:, +\d+)? +// (?:InterfaceMethod|Method|class|String) ',
                     '', code).split('\n\n')

    def check(signature, *operations):
        body, = [method for method in methods if signature in method]
        lines = iter(' '.join(line.split()) for line in body.splitlines())
        for operation in operations:
            if not any(line.endswith(operation) for line in lines):
                raise ValueError(f'{signature} missing {operation}\n{body}')

    parent = 'androidx/activity/result/contract/ActivityResultContracts$OpenDocument'
    create = 'createIntent:(Landroid/content/Context;[Ljava/lang/String;)Landroid/content/Intent;'
    check('probe.PickSnapshot extends ' + parent.replace('/', '.'),
          f'invokespecial {parent}."<init>":()V')
    check(' createIntent(android.content.Context, java.lang.String[]);',
          'aload_0', 'aload_1', 'aload_2', f'invokespecial {parent}.{create}', 'astore_3',
          'invokestatic probe/CustomDocumentKt.access$getBackupTree:(Landroid/content/Context;)Landroid/net/Uri;',
          'ifnull', 'ldc android.provider.extra.INITIAL_URI',
          'invokestatic probe/CustomDocumentKt.access$folderDocument:(Landroid/net/Uri;)Landroid/net/Uri;',
          'checkcast android/os/Parcelable',
          'invokevirtual android/content/Intent.putExtra:(Ljava/lang/String;Landroid/os/Parcelable;)Landroid/content/Intent;',
          'aload_3', 'areturn')
    check(' createIntent(android.content.Context, java.lang.Object);',
          'checkcast "[Ljava/lang/String;"', 'invokevirtual ' + create, 'areturn')
    check(' getBackupTree(android.content.Context);', 'ldc diary_backups',
          'Context.getSharedPreferences:(Ljava/lang/String;I)Landroid/content/SharedPreferences;',
          'ldc tree', 'aconst_null',
          'SharedPreferences.getString:(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;',
          'ifnull', 'android/net/Uri.parse:(Ljava/lang/String;)Landroid/net/Uri;')
    check(' folderDocument(android.net.Uri);', 'aload_0', 'aload_0',
          'android/provider/DocumentsContract.getTreeDocumentId:(Landroid/net/Uri;)Ljava/lang/String;',
          'android/provider/DocumentsContract.buildDocumentUriUsingTree:'
          '(Landroid/net/Uri;Ljava/lang/String;)Landroid/net/Uri;')
    check(' customDocument(', 'androidx.compose.runtime.Composer, int);',
          'invokespecial probe/PickSnapshot."<init>":()V',
          'androidx/activity/compose/ActivityResultRegistryKt.rememberLauncherForActivityResult:'
          '(Landroidx/activity/result/contract/ActivityResultContract;Lkotlin/jvm/functions/Function1;'
          'Landroidx/compose/runtime/Composer;I)Landroidx/activity/compose/ManagedActivityResultLauncher;')
    check('(kotlin.jvm.functions.Function1, android.net.Uri);', 'aload_0', 'aload_1',
          'invokeinterface kotlin/jvm/functions/Function1.invoke:(Ljava/lang/Object;)Ljava/lang/Object;')
    check('(androidx.activity.compose.ManagedActivityResultLauncher);',
          'iconst_1', 'anewarray java/lang/String', 'iconst_0', 'ldc */*', 'aastore',
          'androidx/activity/compose/ManagedActivityResultLauncher.launch:(Ljava/lang/Object;)V')


def verify(paths, directory):
    compiler = [
        'java', '-XX:ActiveProcessorCount=1', '-Xmx512m', '-cp', paths['compiler'],
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-jvm-target', '17', '-Xrender-internal-diagnostic-names',
        '-Xplugin=' + paths['plugin'], '-classpath', paths['libraries'], '-d', directory,
    ]
    subprocess.run([*compiler, SOURCE], check=True, timeout=120)
    code = subprocess.check_output(
        ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
         'probe.PickSnapshot', 'probe.CustomDocumentKt'], text=True, timeout=30)
    verify_bytecode(code)
    verify_invalid(compiler, directory)
    print("Custom OpenDocument reference passed for initial URI, callback, launch and six diagnostics")


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as output:
        verify(json.loads(Path(sys.argv[1]).read_text()), Path(output))
