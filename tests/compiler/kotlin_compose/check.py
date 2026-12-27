"""Compile and execute the same State.kt used by the Kotlin Compose reference."""

import os
from pathlib import Path
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
COMPILER = ROOT / 'build/ziran-compile'


def run(*command, diagnostic=None):
    result = subprocess.run(command, cwd=ROOT, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                            capture_output=True, text=True, timeout=90)
    if diagnostic is None:
        if result.returncode:
            raise ValueError(result.stderr + result.stdout)
    elif result.returncode != 1 or diagnostic not in result.stderr:
        raise ValueError((diagnostic, result.returncode, result.stderr))
    return result.stdout


with tempfile.TemporaryDirectory() as directory:
    image = Path(directory) / 'composition.zx'
    run(COMPILER, 'source', HERE / 'run.ts', '-o', image)
    run(ROOT / 'spec/zx-spec/build/zx01-check', image)
    output = run(ROOT / 'build/ziran-run', image)
    if output != 'Kotlin composition passed\n':
        raise ValueError(output)
    # A compiler may stop at the first error. Isolate each rejected call and
    # reverse the source order to exercise the package declaration pass.
    header, *cases = (HERE / 'Invalid.kt').read_text().strip().split('\n\n')
    imports, *calls = cases
    if len(calls) != 3:
        raise ValueError(calls)
    invalid = Path(directory) / 'Invalid.kt'
    state = HERE / 'State.kt'
    for call in calls:
        invalid.write_text('\n\n'.join([header, imports, call]))
        for pair in [(state, invalid), (invalid, state)]:
            run(COMPILER, 'check', *pair, diagnostic='composable call outside composition: counter')
    invalid.write_text('import other.Composable\n@Composable fun unrelated() = 1\n')
    run(COMPILER, 'check', invalid, diagnostic='unsupported Kotlin annotation Composable')
    invalid.write_text('import androidx.compose.runtime.Composable as UI\n'
                       'fun outside() = later()\n@UI fun later() = 1\n')
    run(COMPILER, 'check', invalid, diagnostic='composable call outside composition: later')
    invalid.write_text('import androidx.compose.runtime.Composable\n'
                       '@Composable fun bad(content: @Composable () -> Int) {\n'
                       '  val event = { content() }\n}\n')
    run(COMPILER, 'check', invalid, diagnostic='composable call outside composition: content')
    selectors = (HERE / 'InvalidRows.kt').read_text()
    for replace, valid in [('remember { it }', 'it'), ('remember { "alarm" }', '"alarm"')]:
        invalid.write_text(selectors.replace(replace, valid))
        run(COMPILER, 'check', invalid, diagnostic='remember outside composition')
    layout = ('import androidx.compose.runtime.*\n'
              'import androidx.compose.runtime.saveable.rememberSaveable\n'
              'import androidx.compose.material3.*\n'
              'import androidx.compose.foundation.layout.*\n'
              'import androidx.compose.foundation.lazy.LazyColumn\n')
    for source, message in [
        ('fun outside() = LaunchedEffect(1) {}', 'effect outside composition: LaunchedEffect'),
        ('fun outside() = produceState(1) {}', 'effect outside composition: produceState'),
        ('@Composable fun missing() = LaunchedEffect() {}', 'LaunchedEffect requires a key'),
        ('@Composable fun bad() = LaunchedEffect(1) { remember { 2 } }', 'remember outside composition'),
        ('fun outside() = AlertDialog({}, {})', 'composable call outside composition: AlertDialog'),
        ('@Composable fun event() = AlertDialog({ remember { 1 } }, {})', 'remember outside composition'),
        ('@Composable fun missing() = AlertDialog(onDismissRequest = {})', 'AlertDialog requires'),
        ('@Composable fun missing() = AlertDialog(confirmButton = {})', 'AlertDialog requires'),
        ('@Composable fun duplicate() = AlertDialog({}, {}, text = {}, text = {})',
         'unexpected or duplicate composition argument'),
        ('fun outside() = remember { 1 }', 'remember outside composition'),
        ('fun outside() = rememberSaveable { mutableIntStateOf(1) }',
         'rememberSaveable outside composition'),
        ('fun outside() = LazyColumn {}', 'composable call outside composition: LazyColumn'),
        ('fun outside() = OutlinedTextField("", {})', 'composable call outside composition: OutlinedTextField'),
        ('@Composable fun incomplete() = OutlinedTextField("")', 'OutlinedTextField requires value and onValueChange'),
        ('@Composable fun change() = OutlinedTextField("", { remember { 1 } })', 'remember outside composition'),
        ('fun outside() = FlowRow {}', 'layout outside composition'),
        ('@Composable fun missing() = FlowRow()', 'missing layout content'),
        ('@Composable fun duplicate() = FlowRow(content = {}) {}', 'duplicate layout content'),
        ('fun outside() = Button({}) {}', 'composable call outside composition: Button'),
        ('@Composable fun noAction() = TextButton(content = {})', 'button requires onClick'),
        ('@Composable fun missing() = OutlinedButton({})', 'missing layout content'),
        ('@Composable fun event() = FilledTonalButton({ remember { 1 } }) {}', 'remember outside composition'),
        ('fun outside() = Box {}', 'layout outside composition'),
        ('fun outside() = key(1) {}', 'key outside composition'),
        ('@Composable fun missing() = Box()', 'missing layout content'),
        ('@Composable fun duplicate() = Box(content = {}) {}', 'duplicate layout content'),
        ('fun outside() = Column {}', 'layout outside composition'),
        ('@Composable fun missing() = Row()', 'missing layout content'),
        ('@Composable fun duplicate() = Column(content = {}) {}', 'duplicate layout content'),
    ]:
        invalid.write_text(layout + source + '\n')
        run(COMPILER, 'check', invalid, diagnostic=message)
    print('Kotlin composition passed on ZX and rejected forty invalid inputs')
