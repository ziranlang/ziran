"""Compare a Java char-by-char scan and TextUtils.indexOf on the same ZX runner."""
from hashlib import sha256
import json
from pathlib import Path
import platform
from statistics import median
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/coverage/android/aosp'))
import text_utils as text

REPEATS = 48
LENGTH = 8192
PROGRAM = '''import android.text.TextUtils;
public class TextSearch {
    public static void main(String[] args) {
        String s = "@CONTENT@";
        int sum = 0;
        for (int i = 0; i < @REPEATS@; i++) {
            char target = (i % 2 == 0) ? 'x' : 'y';
            int start = i % 17;
            @SEARCH@
            sum += found;
        }
        System.out.println(sum);
    }
}
'''
SEARCH = {
    'scalar': '''int found = -1;
            for (int k = start; k < s.length(); k++) {
                if (s.charAt(k) == target) {
                    found = k;
                    break;
                }
            }''',
    'sdk': 'int found = TextUtils.indexOf(s, target, start);',
}


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def measure(root):
    files = [ROOT / 'build' / name for name in ('ziran-compile', 'ziran-run')]
    files += [Path(__file__), Path(text.__file__), ROOT / 'src/compiler/frontends/java/android_text.h']
    before = {str(path.relative_to(ROOT)): digest(path) for path in files}
    images, sources = {}, {}
    for label, code in SEARCH.items():
        folder = root / label
        folder.mkdir()
        caller = folder / 'TextSearch.java'
        caller.write_text(PROGRAM.replace('@CONTENT@', 'a' * (LENGTH - 1) + 'x')
                          .replace('@REPEATS@', str(REPEATS)).replace('@SEARCH@', code))
        sources[label] = digest(caller)
        if label == 'sdk':
            ids, expected = text.reference(folder, caller)
            if ids != ['android/text/TextUtils#indexOf(Ljava/lang/CharSequence;CI)I'] or \
                    expected != f'{(LENGTH - 2) * (REPEATS // 2)}\n'.encode():
                raise ValueError('Unexpected Android reference workload')
        images[label] = text.compile_image(folder, caller)
    binaries = {k: digest(v) for k, v in images.items()}
    samples = {k: [] for k in images}
    for r in range(10):
        for label in (list(images) if r % 2 == 0 else list(reversed(images))):
            start = perf_counter_ns()
            output = text.run_image(images[label])
            elapsed = perf_counter_ns() - start
            if output != expected:
                raise ValueError(f'{label} returned {output!r} instead of {expected!r}')
            if r:
                samples[label].append(elapsed)
    if any(digest(ROOT / name) != value for name, value in before.items()) or \
            any(digest(images[name]) != value for name, value in binaries.items()):
        raise ValueError('Inputs changed during measurement')
    medians = {k: median(v) for k, v in samples.items()}
    return dict(host=platform.platform(), reference=text.SHA256, sdk=text.sdk.load_pin()['sha256'],
                inputs=before, callers=sources, images=binaries, ids=ids, length=LENGTH, searches=REPEATS,
                expected=expected.decode(), metric='ZX launch to exit with stdout, alternating order, one warmup',
                samples_ns=samples, median_ns=medians, scalar_over_sdk=medians['scalar'] / medians['sdk'])


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp).resolve())
    if len(sys.argv) == 2:
        with Path(sys.argv[1]).open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
    print(result['median_ns'], 'scalar / SDK', round(result['scalar_over_sdk'], 2))
