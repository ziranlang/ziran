"""Check Sleep's Bluetooth launch flow with K2 and Sleep's composePaths JSON."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

SOURCE = Path(__file__).with_name('HeartLaunch.kt')


def verify(paths, directory):
    subprocess.run([
        'java', '-XX:ActiveProcessorCount=1', '-Xmx512m', '-cp', paths['compiler'],
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-jvm-target', '17', '-Xrender-internal-diagnostic-names',
        '-Xplugin=' + paths['plugin'], '-classpath', paths['libraries'], '-d', directory, SOURCE,
    ], check=True, timeout=120)
    code = subprocess.check_output(
        ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
         'probe.HeartLaunchKt'], text=True, timeout=30)
    verify_bytecode(code)
    print('Heart Compose reference passed for permission re-check, enable results and exceptions')


def expect(body, *operations):
    lines = (re.sub(r'\s+', ' ', line) for line in body.splitlines())
    for operation in operations:
        if not any(operation in line for line in lines):
            raise ValueError(f'{body.splitlines()[0]} missing or out of order: {operation}')


def verify_bytecode(code):
    registration = 'androidx/activity/compose/ActivityResultRegistryKt.rememberLauncherForActivityResult:'
    launch = 'androidx/activity/compose/ManagedActivityResultLauncher.launch:(Ljava/lang/Object;)V'
    permissions = 'getHeartPermissions:()[Ljava/lang/String;'
    search = ':(Landroidx/compose/runtime/MutableState;Ljava/lang/Object;)V'
    message = ':(Landroidx/compose/runtime/MutableState;Ljava/lang/String;)V'
    fresh = 'java/lang/Object."<init>":()V'
    done = 'kotlin/Unit.INSTANCE:'
    if code.count(registration) != 2 or code.count(launch) != 2:
        raise ValueError('expected two launcher registrations and two launch sites')
    methods = code.split('\n\n')
    compose, = [body for body in methods if registration in body]
    expect(compose, 'heartLaunch(boolean, androidx.compose.runtime.Composer, int)',
           'BluetoothManager.getAdapter:()Landroid/bluetooth/BluetoothAdapter;',
           'ActivityResultContracts$StartActivityForResult."<init>":()V', registration,
           'ActivityResultContracts$RequestMultiplePermissions."<init>":()V', registration)
    getter, = [body for body in methods if 'getHeartPermissions()' in body]
    expect(getter, 'Build$VERSION.SDK_INT:I', 'bipush 31', 'if_icmplt',
           'String android.permission.BLUETOOTH_SCAN', 'String android.permission.BLUETOOTH_CONNECT',
           'goto', 'String android.permission.ACCESS_FINE_LOCATION')
    event, = [body for body in methods if launch in body and permissions in body
              and 'java.util.Map' not in body]
    expect(event, 'ifeq', 'aconst_null', search, 'goto', permissions, launch)

    result, = [body for body in methods if 'ActivityResult.getResultCode:' in body]
    expect(result, 'androidx.activity.result.ActivityResult);', 'ActivityResult.getResultCode:()I',
           'iconst_m1', 'if_icmpne', 'iload_0', 'ifne', fresh, search, 'goto',
           'String Bluetooth must be on to find your monitor.', message, done)
    # A non-OK result and active tracking must both take the same error branch.
    rejected, tracking = re.findall(r'\b(?:if_icmpne|ifne)\s+(\d+)', result)
    if rejected != tracking or f'{rejected}: aload' not in result.split('goto')[-1]:
        raise ValueError('enable result guards must skip search and set the message')

    callback, = [body for body in methods if 'Context.checkSelfPermission:' in body]
    if 'java/util/Map.' in callback:
        raise ValueError('permissions must be re-checked independently of the result map')
    adapter = 'android/bluetooth/BluetoothAdapter.isEnabled:()Z'
    expect(callback, 'java.util.Map);', permissions, 'arraylength', 'aaload',
           'android/content/Context.checkSelfPermission:(Ljava/lang/String;)I',
           'ifeq', 'iconst_1', 'goto', 'iconst_0', 'ifeq', 'iconst_1', 'goto', 'iinc',
           'goto', 'iconst_0', 'ifeq',
           'String Allow Bluetooth discovery in app permissions to find a monitor.', message,
           'goto', 'iload_0', 'ifne', 'ifnull', adapter, 'iconst_1', 'if_icmpne', 'ifeq',
           fresh, search, 'goto', 'String android.bluetooth.adapter.action.REQUEST_ENABLE',
           'android/content/Intent."<init>":(Ljava/lang/String;)V', launch, 'goto')
    # Denial, active tracking and successful search all bypass the enable launch.
    denied, active, enabled = (
        re.findall(r'\b(?:goto|ifne)\s+(\d+)', callback.split(message, 1)[1].split(adapter)[0])
        + re.findall(r'\bgoto\s+(\d+)', callback.split(search, 1)[1].split(launch)[0]))
    if denied != active or enabled != active or not re.search(rf'\b{active}: getstatic .*{done}', callback):
        raise ValueError('denial, tracking and successful search must exit the callback')

    instructions = {int(pc): op for pc, op in re.findall(r'^\s*(\d+): (.*)', callback, re.M)}
    handlers = {kind: tuple(map(int, (start, end, target))) for start, end, target, kind in
                re.findall(r'(\d+)\s+(\d+)\s+(\d+)\s+Class (\S+)', callback)}
    for kind, text in (
        ('java/lang/SecurityException', 'Check Bluetooth permissions in Android settings.'),
        ('android/content/ActivityNotFoundException', 'Turn on Bluetooth in Android settings to find your monitor.'),
    ):
        start, end, target = handlers[kind]
        expect('\n'.join(op for pc, op in instructions.items() if start <= pc < end), adapter, launch)
        handler = '\n'.join(op for pc, op in instructions.items() if pc >= target).split(message, 1)
        if len(handler) != 2 or f'String {text}' not in handler[0]:
            raise ValueError(f'wrong message for {kind}')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as output:
        verify(json.loads(Path(sys.argv[1]).read_text()), Path(output))
