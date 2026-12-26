"""Compare fresh processes for the executable libGDX coverage probes."""
import argparse
import hashlib
import json
from pathlib import Path
from statistics import median
import sys
from tempfile import TemporaryDirectory
from time import perf_counter_ns

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / 'tests/coverage/libgdx'))
import run as suite
import interpolation_cases as curves
import counter_cases as counters


def focused_sources(directory, probes):
    java = directory / 'Reference.java'
    ts = directory / 'client.ts'
    java.write_text(curves.java_imports() + '''
        import com.badlogic.gdx.math.WindowedMean;
        import com.badlogic.gdx.math.FloatCounter;
        import com.badlogic.gdx.math.Vector2;
        import com.badlogic.gdx.math.Vector3;
        class Reference {
    ''' + ''.join(counters.helpers('java')) + curves.helpers('java') + 'public static void main(String[] args) {\n'
        + ''.join(f'System.out.println({expr});\n' for _, _, expr in probes) + '}}\n')
    ts.write_text(f'''import {{print}} from "ziran";
        import {{Vector2}} from "{ROOT}/modules/gdx/gdx.c";
        import {{Vector3}} from "{ROOT}/modules/gdx/vector3.c";
        import {{FloatCounter, WindowedMean, {curves.exports()}}} from "{ROOT}/modules/gdx/math.c";
    ''' + ''.join(counters.helpers('typescript')) + curves.helpers('typescript') + 'export function main() {\n'
        + ''.join(f'print({suite.ts_expression(expr)});\n' for _, _, expr in probes) + '}\n')
    return java, ts


def digest(path):
    with path.open('rb') as source:
        return hashlib.file_digest(source, 'sha256').hexdigest()


def inputs():
    paths = [ROOT / 'build' / name for name in ('ziran-compile', 'ziran-run', 'zx-modules.so')]
    for directory in (ROOT / 'modules/gdx', suite.HERE):
        paths.extend(p for p in directory.iterdir() if p.suffix in {
            '.py', '.java', '.json', '.c', '.h', '.ts', '.bindings'})
    paths.append(Path(__file__).resolve())
    return {str(p.relative_to(ROOT)): digest(p) for p in sorted(paths)}


def measure(directory, focused, rounds):
    jar = suite.reference()
    before = inputs()
    probes = [*curves.cases(), *counters.cases()] if focused else list(suite.cases())
    sources = focused_sources if focused else suite.client_sources
    java, ts = sources(directory, probes)
    suite.lines('javac', '-cp', jar, java)
    commands = {'libgdx-jvm': ['java', '-cp', f'{directory}:{jar}', 'Reference']}
    images = {}
    for source, frontend in [(java, 'java-zx'), (ts, 'typescript-zx')]:
        image = directory / (frontend + '.zx')
        start = perf_counter_ns()
        suite.lines(ROOT / 'ziran', 'build', source, '-o', image)
        images[frontend] = dict(build_ns=perf_counter_ns() - start, bytes=image.stat().st_size,
                                sha256=digest(image))
        commands[frontend] = [ROOT / 'build/ziran-run', image]
    outputs = {name: suite.lines(*command) for name, command in commands.items()}
    for name, values in outputs.items():
        if not values or len(values) != len(probes):
            raise ValueError(f'{name} returned {len(values)} of {len(probes)} values')
        mismatches = [(p[2], got, ref) for p, got, ref in zip(probes, values, outputs['libgdx-jvm'], strict=True)
                      if not suite.equal(got, ref)]
        if mismatches:
            raise ValueError(f'{name}: {len(mismatches)} mismatches, first 8 {mismatches[:8]}')
    samples = {name: [] for name in commands}
    names = list(commands)
    for i in range(rounds):
        offset = i % len(names)
        for name in names[offset:] + names[:offset]:
            start = perf_counter_ns()
            values = suite.lines(*commands[name])
            elapsed = perf_counter_ns() - start
            if values != outputs[name]:
                raise ValueError(f'{name} output changed during timing')
            samples[name].append(elapsed)
    after = inputs()
    if before != after:
        raise ValueError(f'Changed inputs: {[p for p in before.keys() | after.keys() if before.get(p) != after.get(p)]}')
    return dict(scope='interpolation and counters' if focused else 'all executable probes',
                cases=len(probes), version=suite.VERSION, jar_sha256=suite.SHA,
                java=suite.lines('java', '--version')[0], inputs=before, images=images,
                samples_ns=samples, median_ns={k: median(v) for k, v in samples.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--math-extensions', action='store_true')
    parser.add_argument('--rounds', type=int, default=6)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error('rounds must be positive')
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp), args.math_extensions, args.rounds)
    if args.output:
        args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(result['scope'], result['cases'], 'cases, medians (ns)', result['median_ns'])


if __name__ == '__main__':
    main()
