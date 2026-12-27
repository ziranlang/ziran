"""Check Kotlin Compose lowering and diagnostics using Sleep's actual Gradle inputs."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent


def verify(paths, output):
    compiler = [
        'java', '-XX:ActiveProcessorCount=1', '-Xmx512m', '-cp', paths['compiler'],
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-jvm-target', '17', '-Xrender-internal-diagnostic-names',
        '-Xplugin=' + paths['plugin'], '-classpath', paths['libraries'],
        '-d', output, HERE / 'State.kt', HERE / 'Rows.kt', HERE / 'Content.kt',
    ]
    subprocess.run(compiler, check=True, timeout=120)
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.StateKt'], text=True, timeout=30)
    for name in ('counter', 'screen'):
        if not re.search(rf'int {name}\(.*androidx\.compose\.runtime\.Composer, int\)', code):
            raise ValueError(f'{name} did not receive a Composer')
    for call in ('rememberedValue', 'updateRememberedValue', 'mutableIntStateOf', 'mutableStateOf$default',
                 'getIntValue', 'setIntValue', 'getValue', 'setValue'):
        if f'.{call}:' not in code:
            raise ValueError(f'missing Compose operation {call}')
    content = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.ContentKt'], text=True, timeout=30)
    for name, arity in [('wrap', 2), ('slot', 3)]:
        if not re.search(rf'int {name}\(.*Function{arity}<.*androidx\.compose\.runtime\.Composer', content):
            raise ValueError(f'{name} missing composable content parameter')
    rows = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.RowsKt'], text=True, timeout=30)
    for operation in ('LazyColumn', 'item', 'items', 'tick', 'rows'):
        if not re.search(rf'(?:\.|Method ){operation}(?:\$default)?:', rows):
            raise ValueError(f'missing lazy list operation {operation}')
    if not re.search(r'androidx/compose/material3/ScaffoldKt\."Scaffold-[\w-]+":', rows):
        raise ValueError('missing Material 3 scaffold call')
    result = subprocess.run([*compiler, HERE / 'Invalid.kt', HERE / 'InvalidRows.kt'],
                            capture_output=True, text=True, timeout=120)
    if result.returncode != 1:
        raise ValueError(f'expected Kotlin compilation error, got {result.returncode}: {result.stderr}')
    errors = re.findall(r'Invalid.kt:(\d+):\d+: error: \[(\w+)\]', result.stderr)
    row_errors = re.findall(r'InvalidRows.kt:(\d+):\d+: error: \[(\w+)\]', result.stderr)
    if row_errors != [('9', 'COMPOSABLE_INVOCATION')] * 2:
        raise ValueError(result.stderr)
    if result.stderr.count("error:") != 6 or errors != [('6', 'COMPOSABLE_EXPECTED'), ('6', 'COMPOSABLE_INVOCATION'),
                  ('9', 'COMPOSABLE_INVOCATION'), ('12', 'COMPOSABLE_INVOCATION')]:
        raise ValueError(result.stderr)
    print('Kotlin Compose reference passed: state, content, scaffold, lazy items and five invalid call sites')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        verify(json.loads(Path(sys.argv[1]).read_text()), directory)
