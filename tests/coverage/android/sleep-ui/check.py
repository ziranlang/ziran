"""Compare Sleep production UI tokens with the reviewed source inventory.

Run python3 tests/coverage/android/sleep-ui/check.py [sleep_checkout].
--print emits a candidate baseline for review. No API receives passing credit.
"""

import argparse
from collections import Counter
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
CALLS = set('''setContent enableEdgeToEdge BackHandler rememberLauncherForActivityResult
remember rememberSaveable rememberUpdatedState rememberCoroutineScope mutableStateOf
mutableIntStateOf mutableLongStateOf mutableFloatStateOf derivedStateOf snapshotFlow
DisposableEffect LaunchedEffect SideEffect produceState collectAsState collectAsStateWithLifecycle
LifecycleStartEffect LifecycleResumeEffect onDispose onStopOrDispose onPauseOrDispose
Box Column Row FlowRow Spacer LazyColumn items itemsIndexed item rememberLazyListState
rememberScrollState verticalScroll horizontalScroll Canvas Image AndroidView
AlertDialog Button Card Checkbox FilledTonalButton FilterChip HorizontalDivider Icon
IconButton LinearProgressIndicator ListItem MaterialTheme NavigationBar NavigationBarItem
OutlinedButton OutlinedTextField Scaffold Slider SnackbarHost SnackbarHostState Surface
Switch Text TextButton Typography darkColorScheme lightColorScheme Shapes
pointerInput detectHorizontalDragGestures detectTapGestures drawWithCache onDrawBehind
drawLine drawRect drawCircle drawPath painterResource semantics toggleable clickable
weight padding fillMaxWidth fillMaxSize heightIn clip background size height width
windowInsetsPadding statusBarsPadding navigationBarsPadding imePadding'''.split())


def inventory(root):
    revision = subprocess.check_output(['git', '-C', root, 'rev-parse', 'HEAD'], text=True).strip()
    counts = Counter()
    for path in sorted((root / 'src/main').rglob('*.kt')):
        text = path.read_text()
        imports = re.findall(r'^import (androidx\.(?:compose|activity|lifecycle\.compose)\.[\w.*]+)', text, re.M)
        if not imports and '@Composable' not in text:
            continue
        counts.update('import ' + name for name in imports)
        body = re.sub(r'//[^\n]*|/\*.*?\*/|""".*?"""|"(?:\\.|[^"\\])*"', '', text, flags=re.S)
        counts['annotations ' + path.name] += body.count('@Composable')
        counts["callback-types " + path.name] += len(re.findall(r":\s*@Composable\b", body))
        counts.update('call ' + name for name in re.findall(r'\b(\w+)\s*(?=[({])', body) if name in CALLS)
        counts.update('asset ' + name for name in re.findall(r'\b(?:Icons\.Rounded|R\.drawable)\.\w+', body))
    if not counts['call setContent']:
        raise ValueError('missing Sleep UI entry points')
    return f'Sleep {revision}\n' + ''.join(f'{name} {n}\n' for name, n in sorted(counts.items()) if n)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', nargs='?', type=Path, default=HERE.parents[4] / 'kryon/sleep')
    parser.add_argument('--print', action='store_true')
    args = parser.parse_args()
    actual = inventory(args.root)
    if args.print:
        print(actual, end='')
    elif actual != (HERE / 'inventory.txt').read_text():
        raise SystemExit('Sleep UI inventory changed. Review --print against inventory.txt')
    else:
        print('Sleep UI inventory matches. Lexical counts only, no behavior verified.')
