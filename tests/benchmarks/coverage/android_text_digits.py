"""Measure TextUtils.isDigitsOnly with alternating valid and late-invalid inputs."""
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

LENGTH = 512
REPEATS = 16
PROGRAM = '''import android.text.TextUtils;
public class DigitScan {
    public static void main(String[] args) {
        String prefix = "@PREFIX@";
        String valid = prefix + "9";
        String invalid = prefix + "x";
        int result = 0;
        for (int i = 0; i < @REPEATS@; i++) {
            if (TextUtils.isDigitsOnly(i % 2 == 0 ? valid : invalid)) {
                result += i + 1;
            }
        }
        System.out.println(result);
    }
}
'''


def measure(root):
    caller = root / 'DigitScan.java'
    prefix = ('0123456789' * LENGTH)[:LENGTH - 1]
    caller.write_text(PROGRAM.replace('@PREFIX@', prefix).replace('@REPEATS@', str(REPEATS)))
    inputs = [Path(__file__).resolve(), Path(text.__file__), ROOT / 'build/ziran-compile', ROOT / 'build/ziran-run']
    inputs.extend(ROOT / 'src/compiler/frontends/java' / name for name in ('android_text.h', 'character_data.h'))
    hashes = {str(path.relative_to(ROOT)): text.sdk.sha256_of(path) for path in inputs}
    ids, expected = text.reference(root, caller, classification=True)
    if ids != ['android/text/TextUtils#isDigitsOnly(Ljava/lang/CharSequence;)Z'] or expected != b'64\n':
        raise ValueError('Unexpected Android digit scan')
    image = text.compile_image(root, caller)
    image_hash = text.sdk.sha256_of(image)
    samples = []
    for i in range(10):
        start = perf_counter_ns()
        result = text.run_image(image)
        elapsed = perf_counter_ns() - start
        if result != expected:
            raise ValueError('ZX result disagrees with Android')
        if i:
            samples.append(elapsed)
    if (any(text.sdk.sha256_of(ROOT / name) != digest for name, digest in hashes.items()) or
            text.sdk.sha256_of(image) != image_hash):
        raise ValueError('Inputs changed during digit scan')
    return dict(inputs=hashes, host=platform.platform(), sdk=text.sdk.load_pin()['sha256'], source=text.SHA256,
                caller=text.sdk.sha256_of(caller), image=image_hash, ids=ids, length=LENGTH, scans=REPEATS,
                expected=expected.decode(), metric='ZX launch to exit with stdout, one warmup',
                samples_ns=samples, median_ns=median(samples))


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp).resolve())
    if len(sys.argv) == 2:
        with Path(sys.argv[1]).open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
    print('Digit scan median (ns)', result['median_ns'])
