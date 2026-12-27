"""Run with Sleep's composePaths JSON to check lifecycle-aware Flow collection."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

SOURCE = Path(__file__).with_name('FlowLifecycle.kt')
INVALID = '''import androidx.compose.runtime.Composable
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import kotlinx.coroutines.flow.Flow
import kotlinx.coroutines.flow.StateFlow

fun outside(running: StateFlow<Boolean>) { // COMPOSABLE_EXPECTED
    running.collectAsStateWithLifecycle() // COMPOSABLE_INVOCATION
}

@Composable
fun invalid(running: StateFlow<Boolean>, goals: Flow<Int>) {
    goals.collectAsStateWithLifecycle() // NO_VALUE_FOR_PARAMETER NO_VALUE_FOR_PARAMETER
    running.collectAsStateWithLifecycle(minActiveState = "CREATED") // ARGUMENT_TYPE_MISMATCH
    val wrong: State<Int> = goals.collectAsStateWithLifecycle("480") // INITIALIZER_TYPE_MISMATCH
    val recording by running.collectAsStateWithLifecycle()
    val label: String = recording // INITIALIZER_TYPE_MISMATCH
    val event: () -> Unit = {
        goals.collectAsStateWithLifecycle(480) // COMPOSABLE_INVOCATION
    }
}
'''


def verify_invalid(compiler, directory):
    invalid = directory / 'InvalidFlowLifecycle.kt'
    invalid.write_text(INVALID)
    expected = [(number, name) for number, line in enumerate(INVALID.splitlines(), 1)
                for name in line.partition('// ')[2].split()]
    result = subprocess.run([*compiler, invalid], capture_output=True, text=True, timeout=120)
    errors = [(int(line), name) for line, name in re.findall(
        r'InvalidFlowLifecycle\.kt:(\d+):\d+: error: \[(\w+)\]', result.stderr)]
    if result.returncode != 1 or errors != expected or result.stderr.count('error:') != len(expected):
        raise ValueError(f'expected {expected}, got {errors}\n{result.stderr}')


def verify(paths, directory):
    compiler = [
        'java', '-XX:ActiveProcessorCount=1', '-Xmx512m', '-cp', paths['compiler'],
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-jvm-target', '17', '-Xrender-internal-diagnostic-names',
        '-Xplugin=' + paths['plugin'], '-classpath', paths['libraries'], '-d', directory,
    ]
    subprocess.run([*compiler, SOURCE, SOURCE.with_name('AudioLifecycle.kt'),
                    SOURCE.with_name('LifecycleTrace.kt')], check=True, timeout=120)
    trace = subprocess.check_output(
        ['java', '-XX:ActiveProcessorCount=1', '-cp', f"{directory}:{paths['libraries']}",
         'probe.LifecycleTraceKt'], text=True, timeout=30)
    if trace.splitlines() != [
        'ON_CREATE CREATED', 'ON_START STARTED', 'ON_RESUME RESUMED',
        'ON_PAUSE STARTED', 'ON_RESUME RESUMED', 'ON_PAUSE STARTED',
        'ON_STOP CREATED', 'ON_START STARTED', 'ON_STOP CREATED', 'ON_DESTROY DESTROYED',
    ]:
        raise ValueError(f'unexpected AndroidX transitions: {trace}')
    code = subprocess.check_output(
        ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
         'probe.FlowLifecycleKt'], text=True, timeout=30)
    verify_bytecode(code)
    audio = subprocess.check_output(
        ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
         'probe.AudioLifecycleKt'], text=True, timeout=30)
    body = audio.split(' audioLifecycle(', 1)[1].split('\n\n', 1)[0]
    if body.count('.collectAsState:(Lkotlinx/coroutines/flow/StateFlow;') != 2:
        raise ValueError('audio status requires two StateFlow collections')
    calls = re.findall(r'\.LifecycleStartEffect:\((.*?)Landroidx/lifecycle/LifecycleOwner;', body)
    if calls != ['Ljava/lang/Object;' * 2, 'Ljava/lang/Object;']:
        raise ValueError(f'unexpected audio start effect keys: {calls}')
    names = sorted(path.stem for path in (directory / 'probe').glob('AudioLifecycleKt$*.class'))
    cleanup = subprocess.check_output(
        ['javap', '-J-XX:ActiveProcessorCount=1', '-p', '-c', '-classpath', directory,
         *['probe.' + name for name in names]], text=True, timeout=30)
    methods = [part for part in cleanup.split('\n\n') if 'void runStopOrDisposeEffect()' in part]
    if len(methods) != 2 or sum('Function1.invoke:' in part for part in methods) != 1:
        raise ValueError(f'expected two cleanup methods and one stop callback: {names}')
    verify_invalid(compiler, directory)
    print('Lifecycle Flow reference passed for six collections, two audio start effects and eight diagnostics')


def verify_bytecode(code):
    collect = 'androidx/lifecycle/compose/FlowExtKt.collectAsStateWithLifecycle:(Lkotlinx/coroutines/flow/'
    tail = ('Landroidx/lifecycle/LifecycleOwner;Landroidx/lifecycle/Lifecycle$State;'
            'Lkotlin/coroutines/CoroutineContext;Landroidx/compose/runtime/Composer;II)'
            'Landroidx/compose/runtime/State;')
    state_flow = collect + 'StateFlow;' + tail
    flow = collect + 'Flow;Ljava/lang/Object;' + tail
    body = code.split(' sleepFlows(', 1)[1].split('\n\n', 1)[0]
    if body.count(collect) != 4:
        raise ValueError('expected four lifecycle collections')
    lines = iter(body.splitlines())
    for operation in ('androidx.compose.runtime.Composer, int);', state_flow,
                      'CollectionsKt.emptyList:', flow, ' 480', 'Integer.valueOf:', flow,
                      'Lifecycle.getCurrentStateFlow:', 'Lifecycle$State.CREATED:', state_flow):
        if not any(operation in line for line in lines):
            raise ValueError(f'missing or out of order: {operation}')

    # Match the delegate helpers by return type, independently of lambda numbering.
    reads = re.findall(r'sleepFlows\$lambda\$\d+:\(Landroidx/compose/runtime/State;\)(\S+)', body)
    if reads != ['Z', 'Ljava/util/List;', 'I', 'Landroidx/lifecycle/Lifecycle$State;']:
        raise ValueError(f'unexpected delegated read types: {reads}')
    getter = 'androidx/compose/runtime/State.getValue:()Ljava/lang/Object;'
    if code.count(getter) != len(reads):
        raise ValueError('expected four Compose State reads')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as output:
        verify(json.loads(Path(sys.argv[1]).read_text()), Path(output))
