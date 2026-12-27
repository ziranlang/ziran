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


def ts_import(name):
    return 'Array as GdxArray' if name == 'com.badlogic.gdx.utils.Array' else name.split('.')[-1]


def collection_or_vector_sources(directory, probes, cases):
    java = directory / 'Reference.java'
    ts = directory / 'client.ts'
    if cases is suite.bits_cases:
        imports = [('com.badlogic.gdx.utils.Bits', 'collections.c')]
    elif cases is suite.unicode_cases:
        imports = [('com.badlogic.gdx.utils.CharArray', 'arrays.c')]
    elif cases is suite.array_random_cases:
        imports = [(cases.PACKAGE + name, 'arrays.c') for name in cases.TYPES if name != 'Array']
        imports.extend([(cases.PACKAGE + 'Array', 'collections.c'), (suite.random_cases.M, 'math.c')])
    elif cases is suite.random_cases:
        imports = [(cases.M, 'math.c'), (cases.R, 'math.c'), (cases.V + '2', 'gdx.c'),
                   (cases.V + '3', 'vector3.c'), (cases.V + '4', 'vector3.c')]
    elif cases is suite.vector4_cases:
        imports = [(cases.V, 'vector3.c'), (cases.V3, 'vector3.c'), (cases.V2, 'gdx.c'), (cases.CURVE, 'math.c')]
    elif cases is suite.quaternion_cases:
        imports = [(cases.Q, 'math.c'), (cases.M, 'math.c'), (cases.M3, 'math.c'), (cases.V, 'vector3.c')]
    elif cases is suite.matrix4_cases:
        imports = [(cases.M, 'math.c'), (cases.M3, 'math.c'), (cases.A, 'math.c'), (cases.Q, 'math.c'),
                   (cases.V, 'vector3.c'), (cases.RAY, 'vector3.c'), (cases.BOX, 'vector3.c')]
    elif cases is suite.matrix_cases:
        imports = [(cases.M, 'math.c'), (cases.AFFINE, 'math.c'), (cases.V2, 'gdx.c'), (cases.V3, 'vector3.c')]
    elif cases is suite.affine_cases:
        imports = [(cases.AFFINE, 'math.c'), (cases.VECTOR, 'gdx.c')]
    elif cases is suite.frustum_cases:
        imports = [(cases.OBB, 'vector3.c'), (cases.F, 'vector3.c'), (cases.M, 'math.c'), (cases.V, 'vector3.c'), (cases.BOX, 'vector3.c')]
    elif cases is suite.collision_cases:
        imports = [(cases.V, 'vector3.c'), (cases.PLANE, 'vector3.c'), (cases.PLANE + '.PlaneSide', 'contracts.c')]
        imports.extend((cases.PACKAGE + name, 'vector3.c') for name in cases.CLASSES)
    elif cases is suite.rectangle_cases:
        imports = [('com.badlogic.gdx.math.Rectangle', 'gdx.c'), ('com.badlogic.gdx.math.Vector2', 'gdx.c'),
                   ('com.badlogic.gdx.math.Circle', 'geometry.c')]
    elif cases is suite.queue_cases:
        imports = [('com.badlogic.gdx.utils.Queue', 'collections.c'),
                   ('com.badlogic.gdx.utils.Queue.QueueIterator', 'collections.c'),
                   ('com.badlogic.gdx.utils.Queue.QueueIterable', 'collections.c'),
                   ('com.badlogic.gdx.math.GridPoint2', 'geometry.c')]
    else:
        imports = [('com.badlogic.gdx.math.Vector2', 'gdx.c'), ('com.badlogic.gdx.math.Vector3', 'vector3.c')]
    java.write_text(''.join(f'import {name};\n' for name, _ in imports) + 'class Reference {\n'
                    + ''.join(cases.helpers('java')) + 'public static void main(String[] args) {\n'
                    + ''.join(f'System.out.println({expr});\n' for _, _, expr in probes) + '}}\n')
    ts.write_text('import {print} from "ziran";\n'
                  + ''.join(f'import {{{ts_import(name)}}} from "{ROOT}/modules/gdx/{file}";\n'
                            for name, file in imports)
                  + ''.join(cases.helpers('typescript')) + 'export function main() {\n'
                  + ''.join(f'print({suite.ts_expression(expr)});\n' for _, _, expr in probes) + '}\n')
    return java, ts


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
    paths.extend([Path(__file__).resolve(), ROOT / 'modules/text/ziran_text.h',
                  ROOT / 'modules/bytes/ieee754.h', ROOT / 'modules/math/ziran_vector.h',
                  ROOT / 'modules/math/ziran_vector3.h', ROOT / 'modules/math/ziran_matrix3.h',
                  ROOT / 'modules/math/ziran_matrix4.h', ROOT / 'modules/math/ziran_quaternion.h',
                  ROOT / 'modules/ui/components.h'])
    return {str(p.relative_to(ROOT)): digest(p) for p in sorted(paths)}


def measure(directory, scope, rounds):
    jar = suite.reference()
    before = inputs()
    groups = {'Bits': suite.bits_cases, 'vector extensions': suite.vector_cases, 'Queue': suite.queue_cases,
              'CharArray Unicode': suite.unicode_cases, 'Rectangle': suite.rectangle_cases,
              'collision primitives': suite.collision_cases, 'affine transforms': suite.affine_cases,
              '3x3 matrices': suite.matrix_cases, '4x4 matrices': suite.matrix4_cases,
              'quaternions': suite.quaternion_cases, '4D vectors': suite.vector4_cases,
              'seeded streams and directions': suite.random_cases,
              'array sampling': suite.array_random_cases, 'frustum': suite.frustum_cases}
    if scope in groups:
        cases = groups[scope]
        probes = list(cases.cases())
        java, ts = collection_or_vector_sources(directory, probes, cases)
    elif scope == 'interpolation and counters':
        probes = [*curves.cases(), *counters.cases()]
        java, ts = focused_sources(directory, probes)
    else:
        probes = list(suite.cases())
        java, ts = suite.client_sources(directory, probes)
    native = scope in {'frustum', '4x4 matrices', 'all executable probes'}
    commands = {'libgdx-jvm': suite.jvm_command(jar, java, native=native)}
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
                      if not suite.probe_equal(p[0], got, ref, p[1])]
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
    return dict(scope=scope,
                cases=len(probes), version=suite.VERSION, jar_sha256=suite.SHA,
                natives_sha256=suite.NATIVES_SHA if native else None,
                java=suite.lines('java', '--version')[0], inputs=before, images=images,
                samples_ns=samples, median_ns={k: median(v) for k, v in samples.items()})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    group.add_argument('--math-extensions', dest='scope', action='store_const', const='interpolation and counters')
    group.add_argument('--bits', dest='scope', action='store_const', const='Bits')
    group.add_argument('--array-random', dest='scope', action='store_const', const='array sampling')
    group.add_argument('--random', dest='scope', action='store_const', const='seeded streams and directions')
    group.add_argument('--vector4', dest='scope', action='store_const', const='4D vectors')
    group.add_argument('--vectors', dest='scope', action='store_const', const='vector extensions')
    group.add_argument('--queue', dest='scope', action='store_const', const='Queue')
    group.add_argument('--unicode', dest='scope', action='store_const', const='CharArray Unicode')
    group.add_argument('--rectangle', dest='scope', action='store_const', const='Rectangle')
    group.add_argument('--matrix', dest='scope', action='store_const', const='3x3 matrices')
    group.add_argument('--quaternion', dest='scope', action='store_const', const='quaternions')
    group.add_argument('--matrix4', dest='scope', action='store_const', const='4x4 matrices')
    group.add_argument('--affine', dest='scope', action='store_const', const='affine transforms')
    group.add_argument('--frustum', dest='scope', action='store_const', const='frustum')
    group.add_argument('--collision', dest='scope', action='store_const', const='collision primitives')
    parser.set_defaults(scope='all executable probes')
    parser.add_argument('--rounds', type=int, default=6)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.rounds < 1:
        parser.error('rounds must be positive')
    with TemporaryDirectory() as tmp:
        result = measure(Path(tmp), args.scope, args.rounds)
    if args.output:
        args.output.write_text(json.dumps(result, indent=2) + '\n')
    print(result['scope'], result['cases'], 'cases, medians (ns)', result['median_ns'])


if __name__ == '__main__':
    main()
