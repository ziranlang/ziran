"""Compile and execute the same State.kt used by the Kotlin Compose reference."""

import os
import runpy
import shlex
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


def window_host(directory, activity=False):
    # Bind the real window and scroll services without opening a desktop window.
    binary = Path(directory) / ('activity-window' if activity else 'window-host')
    driver = [HERE / 'activity-window.c', 'modules/private-storage/posix.c'] if activity else [
        'tests/zx-image/run-native.c']
    gtk = shlex.split(run('pkg-config', '--cflags', '--libs', 'gtk+-3.0'))
    run('cc', '-std=gnu11', '-Isrc', '-Imodules/host', '-Wl,--export-dynamic',
        '-o', binary, HERE / 'window-host.c', *driver,
        'modules/react/platform.c', 'modules/react/pictures.c', 'modules/scroll/host.c',
        'modules/host/services.c', 'modules/host/activity-lifecycle/native.c',
        'modules/json/host.c', 'src/zx/context.c', 'src/zx/apps.c',
        'build/zx-view.so', 'build/zx-html.so', '-Wl,--whole-archive', 'build/libzx.a',
        '-Wl,--no-whole-archive', *gtk, '-l:libcurl.so.4', '-lm', '-ldl', '-lpthread')
    return binary


with tempfile.TemporaryDirectory() as directory:
    image = Path(directory) / 'composition.zx'
    run(COMPILER, 'source', HERE / 'run.ts', '-o', image)
    run(ROOT / 'spec/zx-spec/build/zx01-check', image)
    window = window_host(directory)
    output = run(window, image)
    if output != 'Kotlin composition passed\n':
        raise ValueError(output)
    for source, expected in [
        ('permissions.ts', 'Permission launchers passed'),
        ('flag.ts', 'Shared modifiers passed'),
        ('images.ts', 'Bundled images passed'),
        ('toggle.ts', 'Toggle rows passed'),
        ('snackbars.ts', 'Snackbars passed'),
        ('progress.ts', 'Progress passed'),
        ('steps.ts', 'Kotlin progress passed'),
        ('derived.ts', 'Derived state passed'),
        ('effect-jobs.ts', 'Effect jobs passed'),
        ('state-map.ts', 'State maps passed'),
        ('collected-map.ts', 'Collected maps passed'),
        ('audio-lifecycle.ts', 'Audio lifecycle passed'),
        ('MemberScope.kt', 'Member scope passed'),
        ('CsvFields.kt', 'CSV fields passed'),
        ('Filter.kt', 'Filtered stream passed'),
        ('DiaryStreams.kt', 'Diary streams passed'),
        ('Journal.kt', 'Diary JSON passed'),
        ('Events.kt', 'Events passed'),
        ('StageGroups.kt', 'Stage groups passed'),
        ('HealthFields.kt', 'Health fields passed'),
    ]:
        run(COMPILER, 'source', HERE / source, '-o', image)
        run(ROOT / 'spec/zx-spec/build/zx01-check', image)
        output = run(window, image)
        if output != expected + '\n':
            raise ValueError((source, output))
    run(COMPILER, 'source', HERE / 'StageTimes.kt', '-o', image)
    run(ROOT / 'spec/zx-spec/build/zx01-check', image)
    output = run(ROOT / 'build/ziran-run', image)
    if output != 'Time zones passed\n':
        raise ValueError(('StageTimes.kt', output))
    # These examples require platform activities and content resolvers to run.
    for source in ['ActivityContracts.kt', 'CustomDocument.kt', 'UriAccess.kt', 'FlowLifecycle.kt', 'Archive.kt']:
        run(COMPILER, 'source', HERE / source, '-o', image)
        run(ROOT / 'spec/zx-spec/build/zx01-check', image)
    # Android Context references require the private storage service.
    host = runpy.run_path(str(HERE.parent / 'kotlin_android_context/check.py'))['host']
    context_host = host(Path(directory))
    for source, expected in [('host-context.ts', 'Host context passed'),
                             ('pickers.ts', 'Android pickers passed'),
                             ('activity.ts', 'Activity lifecycle passed')]:
        run(COMPILER, 'source', HERE / source, '-o', image)
        run(ROOT / 'spec/zx-spec/build/zx01-check', image)
        if run(context_host, image) != expected + '\n':
            raise ValueError(source)
    run(COMPILER, 'source', HERE / 'Activity.kt', '-o', image)
    run(ROOT / 'spec/zx-spec/build/zx01-check', image)
    if run(window_host(directory, activity=True), image) != 'Activity window passed\n':
        raise ValueError('Standalone Kotlin activity window')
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
    for name in ['window', 'document', 'navigator']:
        invalid.write_text(f'fun main() {{ println({name}) }}\n')
        run(COMPILER, 'check', invalid, diagnostic=name)
    selectors = (HERE / 'InvalidRows.kt').read_text()
    for replace, valid in [('remember { it }', 'it'), ('remember { "alarm" }', '"alarm"')]:
        invalid.write_text(selectors.replace(replace, valid))
        run(COMPILER, 'check', invalid, diagnostic='remember outside composition')
    layout = ('import androidx.compose.runtime.*\n'
              'import androidx.compose.runtime.saveable.rememberSaveable\n'
              'import androidx.lifecycle.compose.LifecycleResumeEffect\n'
              'import androidx.compose.material3.*\n'
              'import androidx.compose.foundation.layout.*\n'
              'import androidx.compose.ui.graphics.Color\n'
              'import androidx.compose.foundation.Canvas\n'
              'import androidx.compose.foundation.gestures.*\n'
              'import androidx.compose.ui.input.pointer.pointerInput\n'
              'import androidx.compose.ui.draw.drawWithCache\n'
              'import androidx.compose.ui.Modifier\n'
              'import androidx.compose.foundation.lazy.LazyColumn\n')
    for source, message in [
        ('@Composable fun bad() = Column(Modifier.safeDrawingPadding(1)) {}', 'safeDrawingPadding takes no arguments'),
        ('@Composable fun bad() = Column(Modifier.imePadding(1)) {}', 'imePadding takes no arguments'),
        ('@Composable fun bad() = LazyColumn(contentPadding = PaddingValues(horizontal = 3, horizontal = 4)) {}', 'duplicate list padding dimension'),
        ('fun outside() = Checkbox(true, null)', 'composable call outside composition: Checkbox'),
        ('@Composable fun missing() = Checkbox(false)', 'Checkbox requires checked and onCheckedChange'),
        ('fun outside() = Icon(1, null)', 'composable call outside composition: Icon'),
        ('@Composable fun missing() = Icon(1)', 'Icon requires imageVector and contentDescription'),
        ('import androidx.compose.foundation.lazy.rememberLazyListState\nfun outside() = rememberLazyListState()', 'rememberLazyListState outside composition'),
        ('fun outside() = rememberCoroutineScope()', 'rememberCoroutineScope outside composition'),
        ('fun outside() = HorizontalDivider()', 'composable call outside composition: HorizontalDivider'),
        ('fun outside() = IconButton({}) {}', 'composable call outside composition: IconButton'),
        ('@Composable fun missing() = IconButton({})', 'missing layout content'),
        ('@Composable fun bad() = IconButton({ rememberCoroutineScope() }) {}', 'rememberCoroutineScope outside composition'),
        ('@Composable fun bad() = Canvas(Modifier.pointerInput() { detectTapGestures {} }) {}', 'pointerInput requires a key'),
        ('@Composable fun bad() = Canvas(Modifier.pointerInput(1) { detectHorizontalDragGestures {} }) {}', 'horizontal drag requires change and distance'),
        ('@Composable fun bad() = Canvas(Modifier.pointerInput(1) { detectTapGestures { remember { 1 } } }) {}', 'remember outside composition'),
        ('@Composable fun bad() = Spacer(Modifier.drawWithCache { onDrawBehind { remember { 1 } } })', 'remember outside composition'),
        ('fun bad() = Color(0.5f)', 'packed Color requires an integer'),
        ('fun bad() = Color("blue")', 'TS2345'),
        ('fun outside() = Canvas(Modifier) {}', 'Canvas outside composition'),
        ('@Composable fun missing() = Canvas(Modifier)', 'Canvas requires onDraw'),
        ('@Composable fun bad() = Canvas(Modifier) { Text("log") }', 'composable call outside composition: Text'),
        ('fun outside() = Text("log")', 'composable call outside composition: Text'),
        ('@Composable fun missing() = Text(color = 1)', 'Text requires text'),
        ('@Composable fun duplicate() = Text("x", text = "y")', 'unexpected or duplicate composition argument'),
        ('@Composable fun missing() = Spacer()', 'layout requires modifier'),
        ('@Composable fun gate(on: Boolean = true, body: @Composable () -> Unit) = body()\n@Composable fun bad() = gate(off = true) {}', 'unknown composable argument off'),
        ('@Composable fun gate(on: Boolean = true, body: @Composable () -> Unit) = body()\n@Composable fun bad() = gate(false, on = true) {}', 'duplicate composable argument'),
        ('fun outside() = SnackbarHost(SnackbarHostState())', 'composable call outside composition: SnackbarHost'),
        ('@Composable fun missing() = SnackbarHost()', 'SnackbarHost requires hostState'),
        ('@Composable fun bad() = LifecycleResumeEffect(1) { 42 }', 'TS2345'),
        ('@Composable fun bad() = DisposableEffect(1) { 42 }', 'TS2345'),
        ('fun outside() = LifecycleResumeEffect(1) { onPauseOrDispose {} }', 'effect outside composition: LifecycleResumeEffect'),
        ('@Composable fun bad() = LifecycleResumeEffect() { onPauseOrDispose {} }', 'LifecycleResumeEffect requires a key'),
        ('@Composable fun bad() = LifecycleResumeEffect(1) { onPauseOrDispose { remember { 1 } } }', 'remember outside composition'),
        ('fun outside() = DisposableEffect(1) { onDispose {} }', 'effect outside composition: DisposableEffect'),
        ('@Composable fun bad() = DisposableEffect() { onDispose {} }', 'DisposableEffect requires a key'),
        ('@Composable fun bad() = DisposableEffect(1) { remember { 1 }; onDispose {} }', 'remember outside composition'),
        ('@Composable fun bad() = DisposableEffect(1) { onDispose { remember { 1 } } }', 'remember outside composition'),
        ('@Composable fun bad() = DisposableEffect(1) { arg -> onDispose {} }', 'effect takes no explicit parameter'),
        ('@Composable fun bad() = DisposableEffect(1) { onDispose { arg -> 1 } }', 'effect takes no explicit parameter'),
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
    activity = ('import androidx.activity.compose.BackHandler\n'
                'import androidx.activity.compose.rememberLauncherForActivityResult\n'
                'import androidx.activity.result.contract.ActivityResultContracts\n'
                'import androidx.compose.runtime.Composable\n')
    for source, message in [
        ('fun outside() { BackHandler {} }', 'BackHandler outside composition'),
        ('fun outside() { rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {} }',
         'activity launcher outside composition'),
        ('@Composable fun bad() { rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) }',
         'activity launcher requires onResult'),
        ('@Composable fun bad() { val launcher=rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {}\n launcher.launch(arrayOf("mic")) }',
         'TS2345'),
        ('@Composable fun bad() { val launcher=rememberLauncherForActivityResult(ActivityResultContracts.RequestMultiplePermissions()) {}\n launcher.launch("mic") }',
         'TS2345'),
        ('@Composable fun bad() { rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { val wrong:String = it } }',
         'TS2322'),
        ('@Composable fun bad() { val click: () -> Unit = { rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) {} } }',
         'activity launcher outside composition'),
        ('class Lookalike { fun createIntent(context: android.content.Context, input: Array<String>): android.content.Intent = android.content.Intent("pick") }\n@Composable fun bad() { rememberLauncherForActivityResult(Lookalike()) {} }',
         'TS2741'),
    ]:
        invalid.write_text(activity + source + '\n')
        run(COMPILER, 'source', invalid, '-o', image, diagnostic=message)
    invalid.write_text('import androidx.health.connect.client.permission.HealthPermission\n'
                       'class SleepSessionRecord\n'
                       'fun bad() = HealthPermission.getReadPermission(SleepSessionRecord::class)\n')
    run(COMPILER, 'source', invalid, '-o', image, diagnostic='expected a Health Connect record class')
    invalid.write_text('import androidx.activity.compose.LocalActivity\n'
                       'fun outside() = LocalActivity.current\n')
    run(COMPILER, 'check', invalid, diagnostic='LocalActivity.current outside composition')
    print('Kotlin composition passed on ZX and rejected ninety-one invalid inputs')
