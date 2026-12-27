"""Check Kotlin Compose lowering and diagnostics using Sleep's actual Gradle inputs."""

import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent


def verify_saved(output):
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.SavedKt'], text=True, timeout=30)
    if not re.search(r'String savedFields\(int, .*androidx\.compose\.runtime\.Composer, int\)', code):
        raise ValueError('savedFields did not receive a Composer')
    fields = code.split('androidx/compose/runtime/saveable/RememberSaveableKt.rememberSaveable:')
    if len(fields) != 4:
        raise ValueError('expected three rememberSaveable calls')
    # Only the second input array should contain the boxed id parameter.
    for field, size in zip(fields, (0, 1, 0)):
        if not re.search(rf'iconst_{size}\s+\d+: anewarray .*// class java/lang/Object', field):
            raise ValueError(f'expected {size} rememberSaveable inputs')
    if not re.search(r'iload_0\s+\d+: invokestatic .*Integer.valueOf:\(I\).*\s+\d+: aastore', fields[1]):
        raise ValueError('query missing savedFields id input')
    for operation, count in [('mutableIntStateOf', 1), ('mutableStateOf$default', 2),
                             ('getIntValue', 1), ('setIntValue', 1), ('getValue', 2), ('setValue', 2)]:
        if code.count(f'.{operation}:') != count:
            raise ValueError(f'expected {count} saved state calls to {operation}')


def verify_columns(output):
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.ColumnsKt'], text=True, timeout=30)
    if not re.search(r'void cardBox\(.*Function3<.*ColumnScope, .*Composer, .*Integer, .*Unit>', code):
        raise ValueError('cardBox missing composable ColumnScope content')
    # Column is inline. Its measure policy appears in both the wrapper and the content.
    operations = iter(code.splitlines())
    for operation in ('ColumnKt.columnMeasurePolicy:', 'ColumnScopeInstance.INSTANCE:',
                      'Function3.invoke:', 'void cards(', 'Method cardBox:',
                      'Composer.rememberedValue:', 'Composer.updateRememberedValue:',
                      'Function1.invoke:', 'ColumnKt.columnMeasurePolicy:', 'Function1.invoke:'):
        if not any(operation in line for line in operations):
            raise ValueError(f'missing or out-of-order Column operation {operation}')


def verify_scroll(output):
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.ScrollKt'], text=True, timeout=30)
    signature = 'void calendarScroll(androidx.compose.runtime.Composer, int)'
    if signature not in code:
        raise ValueError('calendarScroll missing Composer')
    body = code.split(signature, 1)[1].split('\n\n', 1)[0]
    instructions = re.findall(r'^\s*\d+: (.+)$', body, re.MULTILINE)
    ops = [' '.join(line.split('//')[0].split()) for line in instructions]
    # Row and Column inline. Track both state locals through the modifier chains.
    calls = ('ColumnKt.columnMeasurePolicy:', 'ScrollKt.rememberScrollState:',
             'SizeKt.fillMaxWidth$default:', 'ScrollKt.horizontalScroll$default:',
             'PaddingKt."padding-', 'Arrangement."spacedBy-', 'RowKt.rowMeasurePolicy:',
             'ScrollKt.verticalScroll$default:', '.safeDrawingPadding:', '.imePadding:')
    found = [(i, call) for i, line in enumerate(instructions) for call in calls if call in line]
    column, remember, fill, horizontal, padding, spacing, row, vertical, safe, ime = calls
    expected = [column, remember, remember, fill, horizontal, padding, spacing, row,
                safe, ime, padding, vertical, fill, padding, column]
    if [call for _, call in found] != expected:
        raise ValueError(f'unexpected calendar scroll layout or modifier order: {found}')
    states = []
    for i, call in found:
        if call == remember:
            initial = (17, 31)[len(states)]
            if ops[i-4] != f'bipush {initial}' or ops[i-1] != 'iconst_0':
                raise ValueError(f'expected explicit scroll offset {initial}: {ops[i-4:i]}')
            store = ops[i+1]
            if not store.startswith('astore') or store in states:
                raise ValueError(f'expected separate scroll state locals: {states}, {store}')
            states.append(store)
        elif call in (horizontal, vertical):
            state = states[0 if call == horizontal else 1].replace('astore', 'aload')
            # Default enabled, flingBehavior and reverseScrolling (mask 14).
            if ops[i-6:i] != [state, 'iconst_0', 'aconst_null', 'iconst_0', 'bipush 14', 'aconst_null']:
                raise ValueError(f'{call} expected {state} and scroll defaults: {ops[i-6:i]}')


def verify_text_styles(output):
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.TextStylesKt'], text=True, timeout=30)
    signature = 'void textStyles(java.lang.String, androidx.compose.runtime.Composer, int)'
    if signature not in code:
        raise ValueError('textStyles missing label or Composer')
    body = code.split(signature, 1)[1].split('\n\n', 1)[0]
    calls = re.split(r'invokestatic .*// Method androidx/compose/material3/TextKt\."Text-[\w-]+":'
                     r'\(Ljava/lang/String;.*', body)
    if len(calls) != 3:
        raise ValueError('expected two Material 3 String Text calls')

    # Kotlin evaluates named expressions in source order, then reloads their
    # temporaries in Text parameter order. Resolve slots without fixing local IDs.
    getters = ('RowScope.weight$default:', 'ColorScheme."getError-', 'FontWeight$Companion.getSemiBold:',
               'TextOverflow$Companion."getEllipsis-', 'Typography.getLabelLarge:')
    for index, expected in enumerate((getters, getters[::-1])):
        instructions = re.findall(r'^\s*\d+: (.+)$', calls[index], re.MULTILINE)
        ops = [' '.join(line.split('//')[0].split()) for line in instructions]
        loads = {}
        for i, line in enumerate(instructions):
            for getter in getters:
                if getter in line:
                    if getter == getters[0] and ops[i-4:i] != ['fconst_1', 'iconst_0', 'iconst_2', 'aconst_null']:
                        raise ValueError('expected RowScope.weight(1f) with default fill')
                    loads[getter] = ops[i+1].replace('store', 'load')
        if tuple(loads) != expected:
            raise ValueError(f'Text {index + 1} evaluated {tuple(loads)} instead of {expected}')
        modifier, color, weight, overflow, style = (loads[key] for key in getters)
        start = len(ops) - 1 - ops[::-1].index('aload_0')
        args = ops[start:start+17]
        if [args[i] for i in (1, 2, 5, 11, 13, 16)] != [modifier, color, weight, overflow, 'iconst_1', style]:
            raise ValueError(f'Text {index + 1} incorrect argument slots: {args}')
        # All other parameters must use Material defaults, including softWrap and minLines.
        defaults = sum(1 << i for i in range(17) if i not in (0, 1, 2, 5, 11, 13, 16))
        if not instructions[-1].endswith(f'// int {defaults}'):
            raise ValueError(f'Text {index + 1} incorrect default mask: {instructions[-1]}')


def verify_plot(output):
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.PlotKt'], text=True, timeout=30)
    if code.count(".pointerInput:") < 2 or "void movementPlot(" not in code:
        raise ValueError("movement chart must register tap and drag handlers")
    if ".drawWithCache:" not in code or "void cachedPlot(" not in code:
        raise ValueError("missing cached drawing modifier")
    # Width and height inline to the high and low halves of each packed Size.
    point = ('DrawScope."getSize-', 'bipush 32', 'fmul', 'DrawScope."getSize-', 'land', 'fmul')
    operations = iter(' '.join(line.split()) for line in code.splitlines())
    for operation in ('void plot(androidx.compose.runtime.Composer, int)',
                      'SizeKt.fillMaxWidth', 'bipush 90', 'SizeKt."height-', 'CanvasKt.Canvas:',
                      *point, 'Offset."constructor-impl"', 'float 0.5f', 'Color."copy-',
                      *point, 'Offset."constructor-impl"', 'double 1.5d', 'DrawScope."toPx-',
                      'StrokeCap$Companion."getRound-', 'DrawScope."drawLine-',
                      'DrawScope."toPx-', 'DrawScope."drawCircle-',
                      *point, 'Offset."constructor-impl"', *point, 'Size."constructor-impl"',
                      'DrawScope."toPx-', 'Stroke."<init>"', 'DrawScope."drawRect-'):
        if not any(operation in line for line in operations):
            raise ValueError(f'missing or out-of-order plot operation {operation}')


def verify_trend_layout(output):
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.TrendLayoutKt'], text=True, timeout=30)
    for operation in ('void bars(', 'BackgroundKt.', 'getCircleShape:', 'SemanticsModifierKt.semantics'):
        if operation not in code:
            raise ValueError(f'missing chart operation {operation}')
    operations = iter(code.splitlines())
    for operation in ('void trendLayout(float, androidx.compose.runtime.Composer, int)',
                      'BoxScope.matchParentSize:', 'BoxKt.Box:', 'SizeKt.fillMaxWidth$default:',
                      'fload_0', 'SizeKt.fillMaxHeight:', 'BoxKt.Box:',
                      'fload_0', 'SizeKt.fillMaxSize:', 'SpacerKt.Spacer:'):
        if not any(operation in line for line in operations):
            raise ValueError(f'missing or out-of-order trend layout operation {operation}')


def verify_registration(output, effects):
    registration = re.search(r'void registration\(int, int, .*?\n\n', effects, re.S)
    descriptor = ('androidx/compose/runtime/EffectsKt.DisposableEffect:(Ljava/lang/Object;'
                  'Ljava/lang/Object;Lkotlin/jvm/functions/Function1;Landroidx/compose/runtime/Composer;I)V')
    if not registration or descriptor not in registration.group():
        raise ValueError('registration missing two-key DisposableEffect')

    # Kotlin inlines onDispose into a generated DisposableEffectResult implementation.
    cleanup = re.search(r'new +#\d+ +// class (probe/EffectsKt\$registration\$\S+onDispose\S+)', effects)
    if not cleanup:
        raise ValueError('registration missing onDispose result')
    code = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, cleanup[1].replace('/', '.')], text=True, timeout=30)
    dispose = code.partition('void dispose();')[2].split('\n\n')[0]
    if not re.search(r'getfield .*\$log\$inlined:.*\s+\d+: aload_0\s+\d+: getfield .*\$key\$inlined:I'
                     r'\s+\d+: ineg\s+\d+: invokestatic .*Integer\.valueOf:.*'
                     r'\s+\d+: invokeinterface .*Function1\.invoke:', dispose):
        raise ValueError(f'registration cleanup must log the negated captured key\n{dispose}')


def verify(paths, output):
    compiler = [
        'java', '-XX:ActiveProcessorCount=1', '-Xmx512m', '-cp', paths['compiler'],
        'org.jetbrains.kotlin.cli.jvm.K2JVMCompiler', '-no-stdlib', '-no-reflect',
        '-jvm-target', '17', '-Xrender-internal-diagnostic-names',
        '-Xplugin=' + paths['plugin'], '-classpath', paths['libraries'],
        '-d', output, HERE / 'State.kt', HERE / 'Rows.kt', HERE / 'Content.kt',
        HERE / 'Saved.kt', HERE / 'Columns.kt', HERE / 'Dialog.kt', HERE / 'Box.kt', HERE / 'Flow.kt', HERE / 'Buttons.kt', HERE / 'Field.kt', HERE / 'Surfaces.kt', HERE / 'Effects.kt',
        HERE / 'TextStyles.kt', HERE / 'Destinations.kt', HERE / 'Dimensions.kt', HERE / 'Settings.kt', HERE / 'Toggle.kt', HERE / 'CollectedMap.kt', HERE / 'Plot.kt',
        HERE / 'Scroll.kt', HERE / 'HostContext.kt', HERE / 'TrendLayout.kt', HERE / 'Icons.kt', HERE / 'Toolbar.kt',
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
    dialog = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.DialogKt'], text=True, timeout=30)
    if not re.search(r'androidx/compose/material3/\w+\."?AlertDialog[-\w]*"?:', dialog):
        raise ValueError('missing Material 3 alert dialog call')
    box = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.BoxKt'], text=True, timeout=30)
    for operation in ('BoxScope', 'BoxKt.', 'void week(', 'void nights(',
                      'Composer.startMovableGroup:', 'Composer.endMovableGroup:'):
        if operation not in box:
            raise ValueError(f'missing Box or movable group operation {operation}')
    flow = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.FlowKt'], text=True, timeout=30)
    for operation in ('FlowRowScope', 'SizeKt.fillMaxWidth', 'getSpaceBetween:', 'getCenterVertically:'):
        if operation not in flow:
            raise ValueError(f'missing flow layout operation {operation}')
    if flow.count('FlowLayoutKt.FlowRow:') != 2 or flow.count('spacedBy-') != 2:
        raise ValueError('expected two FlowRow calls and two spacing values')
    buttons = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.ButtonsKt'], text=True, timeout=30)
    for operation in ('TextButton', 'Button', 'OutlinedButton', 'FilledTonalButton'):
        if f'ButtonKt.{operation}:' not in buttons:
            raise ValueError(f'missing Material button operation {operation}')
    toolbar = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.ToolbarKt'], text=True, timeout=30)
    for operation in ('IconButtonKt.IconButton:', 'DividerKt.', 'void eventScope(', 'createCompositionCoroutineScope'):
        if operation not in toolbar:
            raise ValueError(f'missing toolbar operation {operation}')
    field = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.FieldKt'], text=True, timeout=30)
    for operation in ('OutlinedTextFieldKt.OutlinedTextField:', 'PasswordVisualTransformation',
                      'getAscii-', 'getPassword-', 'getNone:'):
        if operation not in field:
            raise ValueError(f'missing editable field operation {operation}')
    surfaces = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.SurfacesKt'], text=True, timeout=30)
    for operation in ('MaterialThemeKt.MaterialTheme', 'SurfaceKt.', 'CardKt.', 'ListItemKt.'):
        if operation not in surfaces:
            raise ValueError(f'missing Material surface operation {operation}')
    effects = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.EffectsKt'], text=True, timeout=30)
    for operation in ('LaunchedEffect:', 'produceState:', 'LifecycleResumeEffect:'):
        if operation not in effects:
            raise ValueError(f'missing Compose effect {operation}')
    verify_registration(output, effects)
    icons = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.IconsKt'], text=True, timeout=30)
    names = re.findall(r'Icons\.Rounded\.(\w+)', (HERE / 'Icons.kt').read_text())
    if len(set(names)) != 26 or icons.count('IconKt.') != len(names):
        raise ValueError('missing Material vector calls')
    for name in names:
        if f'rounded/{name}Kt.get{name}:' not in icons:
            raise ValueError(f'missing rounded icon {name}')
    host = subprocess.check_output(
        ['javap', '-p', '-c', '-classpath', output, 'probe.HostContextKt'], text=True, timeout=30)
    if 'getLocalContext:' not in host or 'Composer.consume:' not in host:
        raise ValueError('nested composition did not consume LocalContext')
    if 'getLocalActivity:' not in host or host.count('Composer.consume:') < 2:
        raise ValueError('nested composition did not consume LocalActivity')
    verify_scroll(output)
    verify_plot(output)
    verify_trend_layout(output)
    verify_text_styles(output)
    verify_saved(output)
    verify_columns(output)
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
    print('Kotlin Compose reference passed: state, saved fields, columns, independent scroll states, boxes, trend layout, canvas plot, dimensions, navigation, settings, wrapping rows, styled text, buttons, password fields, movable groups, content, scaffold, dialog, lazy items and five invalid call sites')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as directory:
        verify(json.loads(Path(sys.argv[1]).read_text()), directory)
