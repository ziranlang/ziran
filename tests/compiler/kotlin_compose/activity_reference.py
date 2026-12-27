"""Run with Sleep's composePaths JSON to check AndroidX activity result contracts."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

SOURCE = Path(__file__).with_name('ActivityContracts.kt')
# Contract constructor, invalid launch input, incompatible callback result type.
CASES = (
    ('RequestPermission()', 'arrayOf("camera")', 'String'),
    ('RequestMultiplePermissions()', '"camera"', 'Boolean'),
    ('OpenDocument()', '"*/*"', 'Uri'),
    ('OpenDocumentTree()', 'arrayOf("*/*")', 'Uri'),
    ('CreateDocument("application/octet-stream")', 'null', 'Uri'),
    ('StartActivityForResult()', '"intent"', 'android.content.Intent'),
)


def verify_invalid(compiler, directory):
    # Compile all failures together. Derive line numbers as we emit the cases so
    # a failure at one call cannot silently stand in for another.
    lines = '''import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.runtime.Composable

fun outside() {
    rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {}
}

@Composable
fun invalid() {'''.splitlines()
    expected = [(6, 'COMPOSABLE_EXPECTED'), (7, 'COMPOSABLE_INVOCATION')]
    for constructor, argument, result in CASES:
        name = constructor.split('(')[0]
        lines.append(f'    val bad{name} = rememberLauncherForActivityResult('
                     f'ActivityResultContracts.{constructor}) {{')
        lines.append(f'        val wrong: {result} = it')
        expected.append((len(lines), 'INITIALIZER_TYPE_MISMATCH'))
        lines.append('    }')
        lines.append(f'    bad{name}.launch({argument})')
        expected.append((len(lines), 'NULL_FOR_NONNULL_TYPE' if argument == 'null'
                         else 'ARGUMENT_TYPE_MISMATCH'))
    lines.extend(['    val event: () -> Unit = {',
                  '        rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) {}'])
    expected.append((len(lines), 'COMPOSABLE_INVOCATION'))
    lines.extend(['    }', '}'])
    invalid = directory / 'InvalidActivity.kt'
    invalid.write_text('\n'.join(lines) + '\n')
    result = subprocess.run([*compiler, invalid], capture_output=True, text=True, timeout=120)
    errors = [(int(line), name) for line, name in re.findall(
        r'InvalidActivity\.kt:(\d+):\d+: error: \[(\w+)\]', result.stderr)]
    if result.returncode != 1 or errors != expected or result.stderr.count('error:') != len(expected):
        raise ValueError(f'expected {expected}, got {errors}\n{result.stderr}')


def verify(paths, directory):
    compiler = [
        'java', '-XX:ActiveProcessorCount=1', '-Xmx512m', '-cp', paths['compiler'],
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-jvm-target', '17', '-Xrender-internal-diagnostic-names',
        '-Xplugin=' + paths['plugin'], '-classpath', paths['libraries'], '-d', directory,
    ]
    verify_invalid(compiler, directory)
    subprocess.run([*compiler, SOURCE, SOURCE.with_name('Permissions.kt')], check=True, timeout=120)
    code = subprocess.check_output(
        ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
         'probe.ActivityContractsKt'], text=True, timeout=30)
    verify_bytecode(code)
    permissions = subprocess.check_output(
        ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
         'probe.PermissionsKt'], text=True, timeout=30)
    if permissions.count('ActivityResultRegistryKt.rememberLauncherForActivityResult:') != 2:
        raise ValueError('expected both permission launcher registrations')
    if permissions.count('ManagedActivityResultLauncher.launch:(Ljava/lang/Object;)V') != 2:
        raise ValueError('expected both permission callbacks to launch')
    for contract in ('RequestPermission', 'RequestMultiplePermissions'):
        if f'ActivityResultContracts${contract}."<init>":()V' not in permissions:
            raise ValueError(f'missing permission contract {contract}')
    print('Activity Compose reference passed for six contracts, eight launches and 15 diagnostics')


def verify_bytecode(code):
    registration = (
        'androidx/activity/compose/ActivityResultRegistryKt.rememberLauncherForActivityResult:'
        '(Landroidx/activity/result/contract/ActivityResultContract;Lkotlin/jvm/functions/Function1;'
        'Landroidx/compose/runtime/Composer;I)Landroidx/activity/compose/ManagedActivityResultLauncher;'
    )
    launch = 'androidx/activity/compose/ManagedActivityResultLauncher.launch:(Ljava/lang/Object;)V'
    if code.count(registration) != len(CASES) or code.count(launch) != len(CASES):
        raise ValueError('expected one AndroidX registration and launch per contract')
    body = code.split(' activityContracts(', 1)[1].split('\n\n', 1)[0]
    if 'androidx.compose.runtime.Composer, int);' not in body:
        raise ValueError('activityContracts missing Compose parameters')
    for (constructor, _, _), block in zip(CASES, body.split(registration)):
        name = constructor.split('(')[0]
        parameter = 'Ljava/lang/String;' if name == 'CreateDocument' else ''
        init = f'ActivityResultContracts${name}."<init>":({parameter})V'
        if init not in block or (parameter and 'String application/octet-stream' not in block):
            raise ValueError(f'expected {constructor} before registration')

    # The launch method erases its input to Object. Check each argument in the
    # returned event lambda, separately from the six result callbacks.
    methods = code.split('\n\n')
    callbacks = [method.splitlines()[0] for method in methods if 'Function1.invoke:' in method]
    types = ('boolean', 'java.util.Map', 'android.net.Uri', 'android.net.Uri', 'android.net.Uri',
             'androidx.activity.result.ActivityResult')
    if len(callbacks) != len(types) or any(f', {kind});' not in signature
                                          for kind, signature in zip(types, callbacks)):
        raise ValueError(f'unexpected permission or document callbacks: {callbacks}')
    ringtone, = [method for method in methods if 'ActivityResult.getResultCode:' in method]
    lines = iter(ringtone.splitlines())
    for operation in ('ActivityResult.getResultCode:()I', 'iconst_m1', 'if_icmpne',
                      'ActivityResult.getData:()Landroid/content/Intent;', 'ifnull',
                      'String android.intent.extra.ringtone.PICKED_URI',
                      'Intent.getParcelableExtra:(Ljava/lang/String;)Landroid/os/Parcelable;',
                      'android/net/Uri', 'RingtoneManager.isDefault:(Landroid/net/Uri;)Z',
                      'Uri.toString:', 'Function1.invoke:'):
        if not any(operation in line for line in lines):
            raise ValueError(f'ringtone result missing {operation}\n{ringtone}')
    event, = [method for method in methods if launch in method]
    arguments = (
        ('String android.permission.ACTIVITY_RECOGNITION',),
        ('aload_2',),  # Captured heartPermissions array after the first two launchers.
        ('anewarray', 'String */*', 'aastore'),
        ('aconst_null',),
        ('java/time/LocalDate.now:', 'makeConcatWithConstants'),
        ('String android.intent.action.RINGTONE_PICKER', 'Intent."<init>":(Ljava/lang/String;)V',
         'String android.intent.extra.ringtone.TYPE', 'Intent.putExtra:(Ljava/lang/String;I)',
         'String android.intent.extra.ringtone.SHOW_SILENT', 'Intent.putExtra:(Ljava/lang/String;Z)',
         'String android.intent.extra.ringtone.EXISTING_URI', 'RingtoneManager.getDefaultUri:',
         'Uri.parse:', 'Intent.putExtra:(Ljava/lang/String;Landroid/os/Parcelable;)'),
    )
    for case, block, operations in zip(CASES, event.split(launch), arguments):
        lines = iter(block.splitlines())
        for operation in operations:
            if not any(operation in line for line in lines):
                raise ValueError(f'{case[0]} launch missing {operation}')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as output:
        verify(json.loads(Path(sys.argv[1]).read_text()), Path(output))
