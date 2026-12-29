"""Compare repeated immutable unit hashes with the pinned Android ICU implementation."""
import json
from pathlib import Path
import platform
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/coverage/android/aosp'))
import measure_units
import text_utils as zx
import value_classes as values

COUNT = 2048
PROGRAM = '''import android.icu.util.MeasureUnit;
public class UnitHashes {
    public static void main(String[] args) {
        MeasureUnit[] units = {MeasureUnit.METER_PER_SECOND_SQUARED, MeasureUnit.DAY,
                               MeasureUnit.MILLIGRAM_PER_DECILITER, MeasureUnit.TONNE};
        int checksum = 0;
        for (int i = 0; i < @COUNT@; i++) {
            checksum = (checksum * 31) + units[i % units.length].hashCode();
        }
        System.out.println(checksum);
    }
}
'''


def measure(root):
    values.build(root, measure_units.generate)
    jar = values.platform_jar()
    caller = root / 'UnitHashes.java'
    caller.write_text(PROGRAM.replace('@COUNT@', str(COUNT)))
    classes = root / 'classes'
    subprocess.run(['javac', '-J-XX:ActiveProcessorCount=1', '-source', '8', '-target', '8', '-Xlint:none',
                    '-bootclasspath', jar, '-cp', jar, '-d', classes, caller], check=True)
    expected = subprocess.check_output(['java', '-XX:ActiveProcessorCount=1', '-cp', classes, caller.stem], timeout=20)
    if not int(expected):
        raise ValueError('Empty or zero reference checksum')
    paths = [Path(__file__).resolve(), Path(values.__file__), Path(measure_units.__file__), Path(zx.__file__),
             ROOT / 'build/ziran-compile', ROOT / 'build/ziran-run']
    paths.extend(ROOT / 'src/compiler/frontends/java' / name for name in ('android_units.h', 'icu_units.h', 'objects.h'))
    digest = values.sdk.sha256_of
    inputs = {str(path.relative_to(ROOT)): digest(path) for path in paths}
    image = zx.compile_image(root, caller)
    image_hash = digest(image)
    samples = []
    for launch in range(10):
        start = perf_counter_ns()
        actual = zx.run_image(image)
        elapsed = perf_counter_ns() - start
        if actual != expected:
            raise ValueError(f'ZX result {actual!r} differs from Android {expected!r}')
        if launch:
            samples.append(elapsed)
    if digest(image) != image_hash or any(digest(ROOT / name) != h for name, h in inputs.items()):
        raise ValueError('Changed unit benchmark input')
    return dict(inputs=inputs, sdk=digest(jar), source=values.SHA256, caller=digest(caller), image=image_hash,
                host=platform.platform(), metric='ZX launch to exit with stdout, one warmup', calls=COUNT,
                expected=expected.decode(), samples_ns=samples, median_ns=median(samples))


if __name__ == '__main__':
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp).resolve())
    if len(sys.argv) == 2:
        with Path(sys.argv[1]).open('x') as stream:
            json.dump(result, stream, indent=2)
            stream.write('\n')
    print('Unit hash median (ns)', result['median_ns'], 'checksum', result['expected'].strip())
