"""Compare one set of expressions against upstream libGDX and a portable ZX client."""
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
import os
import re
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
import urllib.request

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
VERSION = '1.14.2'
SHA = 'a835710bb135c2c687723b9474d5620f8158af90a96e07ce492f6169d7eee8cc'
PACKAGE = 'com.badlogic.gdx.math.'


def reference():
    cache = Path(os.getenv('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran' / 'coverage'
    cache.mkdir(parents=True, exist_ok=True)
    jar = cache / f'gdx-{VERSION}.jar'
    if jar.exists():
        data = jar.read_bytes()
    else:
        url = f'https://repo.maven.apache.org/maven2/com/badlogicgames/gdx/gdx/{VERSION}/{jar.name}'
        with urllib.request.urlopen(url, timeout=60) as response:
            data = response.read()
    if hashlib.sha256(data).hexdigest() != SHA:
        raise SystemExit(f'libGDX {VERSION} checksum mismatch')
    if not jar.exists():
        jar.write_bytes(data)
    return jar


def cases():
    v = 'new Vector2(3,4)'
    r = 'new Rectangle(1,2,4,6)'
    for signature, expression in [
        ('<init>()', 'new Vector2().x'), ('<init>(float,float)', v + '.y'),
        ('<init>(Vector2)', f'new Vector2({v}).x'), ('len()', v + '.len()'),
        ('len2()', v + '.len2()'), ('set(float,float)', v + '.set(6,7).x'),
        ('set(Vector2)', v + '.set(new Vector2(1,2)).y'), ('cpy()', v + '.cpy().y'),
        ('add(float,float)', v + '.add(-4,5).x'), ('add(Vector2)', f'{v}.add({v}).y'),
        ('sub(float,float)', v + '.sub(2,1).y'), ('sub(Vector2)', f'{v}.sub({v}).x'),
        ('scl(float)', v + '.scl(3).y'), ('scl(float,float)', v + '.scl(2,-1).y'),
        ('scl(Vector2)', f'{v}.scl({v}).x'), ('nor()', v + '.nor().x'),
        ('nor()', 'new Vector2().nor().x'), ('dot(Vector2)', f'{v}.dot({v})'),
        ('dot(float,float)', v + '.dot(-4,3)'), ('crs(float,float)', v + '.crs(4,3)'),
        ('crs(Vector2)', f'{v}.crs({v})'), ('isZero()', v + '.isZero()'),
        ('setZero()', v + '.setZero().y'), ('dst(float,float)', v + '.dst(6,8)'),
        ('dst2(float,float)', v + '.dst2(6,8)'), ('dst(Vector2)', f'{v}.dst({v})'),
        ('dst2(Vector2)', f'{v}.dst2({v})'), ('rotateDeg(float)', v + '.rotateDeg(90).x'),
        ('rotateRad(float)', v + '.rotateRad(1).y'),
        ('lerp(Vector2,float)', v + '.lerp(new Vector2(7,8),1).y'),
        ('mulAdd(Vector2,float)', f'{v}.mulAdd({v},-2).x')]:
        yield 'Vector2', signature, expression
    for signature, expression in [
        ('<init>()', 'new Rectangle().width'), ('<init>(float,float,float,float)', r + '.height'),
        ('<init>(Rectangle)', f'new Rectangle({r}).width'), ('area()', r + '.area()'),
        ('perimeter()', r + '.perimeter()'), ('setSize(float)', r + '.setSize(3).height'),
        ('setSize(float,float)', r + '.setSize(3,9).height'),
        ('set(float,float,float,float)', r + '.set(1,3,4,5).y'),
        ('set(Rectangle)', f'new Rectangle().set({r}).height'),
        ('getCenter(Vector2)', r + '.getCenter(new Vector2()).y'),
        ('setCenter(Vector2)', f'{r}.setCenter({v}).x'), ('setCenter(float,float)', r + '.setCenter(7,8).y'),
        ('setPosition(Vector2)', f'{r}.setPosition({v}).y'), ('setPosition(float,float)', r + '.setPosition(-1,6).x'),
        ('contains(float,float)', r + '.contains(5,8)'), ('contains(float,float)', r + '.contains(0,2)'),
        ('contains(Vector2)', f'{r}.contains({v})'), ('contains(Rectangle)', f'{r}.contains({r})'),
        ('overlaps(Rectangle)', r + '.overlaps(new Rectangle(5,2,1,1))'),
        ('overlaps(Rectangle)', r + '.overlaps(new Rectangle(4,2,1,1))')]:
        yield 'Rectangle', signature, expression
    for key in ['X', 'Y', 'Width', 'Height']:
        yield 'Rectangle', f'get{key}()', f'{r}.get{key}()'
        yield 'Rectangle', f'set{key}(float)', f'{r}.set{key}(17).{key.lower()}'
    # Append to preserve the original case IDs. Probe mutation, both branches,
    # zero vectors and argument overloads, against the pinned Java implementation.
    for method in ['limit', 'limit2', 'setLength', 'setLength2']:
        for value in [0, 2, 40]:
            for component in ['x', 'y']:
                yield 'Vector2', f'{method}(float)', f'{v}.{method}({value}).{component}'
        yield 'Vector2', f'{method}(float)', f'new Vector2().{method}(2).x'
    for lo, hi in [(1, 3), (6, 8), (1, 8)]:
        for component in ['x', 'y']:
            yield 'Vector2', 'clamp(float,float)', f'{v}.clamp({lo},{hi}).{component}'
    yield 'Vector2', 'clamp(float,float)', 'new Vector2().clamp(1,2).x'
    for method in ['angle', 'angleDeg', 'angleRad']:
        for vector in [v, 'new Vector2(-3,-4)', 'new Vector2()']:
            yield 'Vector2', f'{method}()', f'{vector}.{method}()'
            yield 'Vector2', f'{method}(Vector2)', f'{vector}.{method}(new Vector2(-1,2))'
    for method in ['setAngle', 'setAngleDeg', 'setAngleRad', 'rotate']:
        for value in [-1, 0, 1]:
            for component in ['x', 'y']:
                yield 'Vector2', f'{method}(float)', f'{v}.{method}({value}).{component}'
    for method in ['rotateAround', 'rotateAroundDeg', 'rotateAroundRad']:
        for component in ['x', 'y']:
            yield 'Vector2', f'{method}(Vector2,float)', f'{v}.{method}(new Vector2(1,2),-1).{component}'
    for direction in [-1, 0, 1]:
        for component in ['x', 'y']:
            yield 'Vector2', 'rotate90(int)', f'{v}.rotate90({direction}).{component}'
    for method in ['isOnLine', 'isCollinear', 'isCollinearOpposite', 'isPerpendicular',
                   'hasSameDirection', 'hasOppositeDirection']:
        for other in ['new Vector2(6,8)', 'new Vector2(-6,-8)', 'new Vector2(-4,3)', 'new Vector2()']:
            yield 'Vector2', f'{method}(Vector2)', f'{v}.{method}({other})'
            if method not in ['hasSameDirection', 'hasOppositeDirection']:
                yield 'Vector2', f'{method}(Vector2,float)', f'{v}.{method}({other},0.1f)'
    for method in ['isZero', 'isUnit']:
        for vector in [v, 'new Vector2()', 'new Vector2(1,0)']:
            yield 'Vector2', f'{method}(float)', f'{vector}.{method}(0.1f)'
            if method == 'isUnit':
                yield 'Vector2', f'{method}()', f'{vector}.{method}()'
    for other in ['new Vector2(3,4)', 'new Vector2(3.1f,4)', 'new Vector2(8,9)']:
        yield 'Vector2', 'epsilonEquals(Vector2)', f'{v}.epsilonEquals({other})'
        yield 'Vector2', 'epsilonEquals(Vector2,float)', f'{v}.epsilonEquals({other},0.2f)'
    yield 'Vector2', 'epsilonEquals(Vector2)', 'new Vector2().epsilonEquals(null)'
    yield 'Vector2', 'epsilonEquals(Vector2,float)', 'new Vector2().epsilonEquals(null,0.2f)'
    for x in [3, 3.1, 8]:
        yield 'Vector2', 'epsilonEquals(float,float)', f'{v}.epsilonEquals({x}f,4)'
        yield 'Vector2', 'epsilonEquals(float,float,float)', f'{v}.epsilonEquals({x}f,4,0.2f)'
    for component in ['x', 'y']:
        yield 'Vector2', 'mulAdd(Vector2,Vector2)', f'{v}.mulAdd(new Vector2(2,-1),new Vector2(-3,4)).{component}'
    for method in ['getPosition', 'getSize']:
        for component in ['x', 'y']:
            yield 'Rectangle', f'{method}(Vector2)', f'{r}.{method}(new Vector2()).{component}'
    yield 'Rectangle', 'getAspectRatio()', f'{r}.getAspectRatio()'
    for method in ['fitInside', 'fitOutside', 'merge']:
        for other in ['new Rectangle(-2,-3,8,2)', 'new Rectangle(1,2,2,12)', r]:
            for component in ['x', 'y', 'width', 'height']:
                yield 'Rectangle', f'{method}(Rectangle)', f'{r}.{method}({other}).{component}'
    for component in ['x', 'y', 'width', 'height']:
        yield 'Rectangle', 'merge(Vector2)', f'{r}.merge(new Vector2(-2,12)).{component}'
        yield 'Rectangle', 'merge(float,float)', f'{r}.merge(12,-2).{component}'


def lines(*command):
    return subprocess.check_output(command, cwd=ROOT, text=True, timeout=300).splitlines()


def ts_expression(expression):
    return re.sub(r'(?<=[0-9])f\b', '', expression)


def target_results(directory, client, count):
    """Execute the same image; packaging alone never establishes a pass."""
    image = directory / (client.stem + '.zx')
    native = directory / (client.stem + '-native')
    web = directory / (client.stem + '-web')
    lines(ROOT / 'ziran', 'build', client, '-o', image)
    results = {'portable': lines('node', HERE.parent / 'portable.ts', image)}
    lines(ROOT / 'ziran', 'build', image, '--target', 'native', '-o', native)
    results['native'] = lines(native)
    lines(ROOT / 'ziran', 'build', image, '--target', 'web', '-o', web)
    if image.read_bytes() != web.with_name(web.name + '-web.zx').read_bytes():
        raise RuntimeError('Browser package changed the portable image')
    results['web'] = lines('node', HERE / 'browser.ts', web, str(count))
    return results


def equal(actual, expected):
    if actual == expected:
        return True
    try:
        return math.isclose(float(actual), float(expected), rel_tol=1e-6, abs_tol=1e-6)
    except ValueError:
        return False


def replay(directory, jar):
    """Run the playable example's real simulation with the same pointer trace."""
    game = ROOT / 'examples/gdx/Catch.java'
    fields = ['score', 'missed', 'player.x', 'drop.x', 'drop.y', 'velocity.y']
    # Move under the first few drops, then deliberately miss until game over.
    trace = [160, 160, 160, 160, 160, 160, 160, 160, 160, 196, 196, 196,
             196, 196, 196, 196, 196, 196, -20, 360, 32, 320, 140, 285]
    steps = 540
    staged = directory / 'examples/gdx/Catch.java'
    staged.parent.mkdir(parents=True)
    staged.write_bytes(game.read_bytes())
    runner = directory / 'Replay.java'
    client = directory / 'replay.ts'
    def loop(index, output):
        moves = ''.join(f'if (i == {i * 10}) game.move({x});\n' for i, x in enumerate(trace))
        lines = ''.join(f'{output}(game.{field});\n' for field in fields)
        return (f'for ({index} i = 0; i < {steps}; i++) {{\n{moves}game.tick();\n'
                f'if (i % 10 == 9) {{\n{lines}}}\n}}\n')
    runner.write_text('import examples.gdx.Catch;\npublic class Replay {\n'
                      + 'public static void main(String[] args) {\nCatch game = new Catch();\n'
                      + loop('int', 'System.out.println') + '}\n}\n')
    client.write_text('import { print } from "ziran";\n'
                      + f'import {{ Catch }} from "{game}";\n'
                      + 'export function main() { const game = new Catch();\n'
                      + loop('let', 'print') + '}\n')
    lines('javac', '-cp', jar, '-d', directory, runner, staged)
    expected = lines('java', '-cp', os.pathsep.join([str(directory), str(jar)]), 'Replay')
    zx = ROOT / 'ziran'
    results = {'java': lines(zx, 'run', runner), 'typescript': lines(zx, 'run', client)}
    if len(expected) != steps // 10 * len(fields):
        raise ValueError('Incomplete libGDX reference replay')
    mismatches = []
    for language, values in results.items():
        for index, (want, got) in enumerate(zip(expected, values, strict=True)):
            if not equal(got, want):
                mismatches.append(dict(client=language, tick=(index // len(fields) + 1) * 10,
                                       field=fields[index % len(fields)], expected=want, actual=got))
    final = dict(zip(fields, expected[-len(fields):], strict=True))
    if int(final['score']) < 1 or int(final['missed']) != 3:
        raise ValueError(f'Replay must cover a catch and game over: {final}')
    return dict(ticks=steps, checkpoints=steps // 10, final=final, mismatches=mismatches)


def suite_data(api, game):
    """Expose the same reference run to the aggregate coverage reporter."""
    source = dict(name='libGDX core', version=VERSION, sha256=SHA, license='Apache-2.0',
                  url=f'https://github.com/libgdx/libgdx/releases/tag/{VERSION}')
    features = []
    results = []
    for key, item in api.items():
        owner = key.split('#')[0].split('$')[0]
        url = f'https://github.com/libgdx/libgdx/blob/{VERSION}/gdx/src/{owner.replace(".", "/")}.java'
        features.append(dict(id=key, name=item['signature'], category=item['kind'], url=url))
        for n, case in enumerate(item.get('cases', []), 1):
            measured = {'Java on ZX': case['java'], 'TypeScript on ZX': case['typescript']}
            measured.update(case.get('targets', {}))
            backends = {client: 'pass' if equal(value, case['expected']) else 'fail'
                        for client, value in measured.items()}
            results.append(dict(id=f'{key}/{n}', feature=key, backends=backends,
                                status='pass' if case['passed'] else 'fail',
                                detail=f"{case['expression']} → upstream {case['expected']}, "
                                       f"Java {case['java']}, TypeScript {case['typescript']}"))
    return dict(inventory={'$schema': '../inventory.schema.json', 'suite': 'libgdx',
                           'sources': [source], 'features': features, 'excluded': []},
                results=results, replay=game)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--json', action='store_true')
    parser.add_argument('--suite', action='store_true', help=argparse.SUPPRESS)
    parser.add_argument('--require-complete', action='store_true')
    parser.add_argument('--zx-only', dest='targets', action='store_false', help='Focused development check; omits native, portable and browser execution')
    args = parser.parse_args()
    if args.suite and not args.targets:
        parser.error('Published suite results require every execution target')
    jar = reference()
    java = ['java', '-cp', jar]
    api = {}
    packages = defaultdict(Counter)
    for line in sorted(lines(*java, HERE / 'Inventory.java', jar)):
        package, kind, signature = line.split('\t')
        packages[package][kind] += 1
        api[signature.split(':')[0]] = dict(kind=kind, signature=signature, status='untested')
    probes = list(cases())
    with TemporaryDirectory() as tmp:
        upstream = Path(tmp) / 'Reference.java'
        client = Path(tmp) / 'client.ts'
        upstream.write_text('import com.badlogic.gdx.math.Vector2; import com.badlogic.gdx.math.Rectangle; class Reference { public static void main(String[] args) {\n'
                            + ''.join(f'System.out.println({expr});\n' for _, _, expr in probes) + '}}\n')
        client.write_text('import {print} from "ziran";\n'
                          + f'import {{Vector2, Rectangle}} from "{ROOT}/modules/gdx/gdx.c";\n'
                          + 'export function main() {\n' + ''.join(f'print({ts_expression(expr)});\n' for _, _, expr in probes) + '}\n')
        expected = lines(*java, upstream)
        actual = lines(ROOT / 'ziran', 'run', client)
        java_client = lines(ROOT / 'ziran', 'run', upstream)
        targets = {}
        if args.targets:
            for name, source in [('Java', upstream), ('TypeScript', client)]:
                for target, values in target_results(Path(tmp), source, len(probes)).items():
                    if len(values) != len(probes):
                        raise RuntimeError(f'Incomplete {name} on {target} results: {len(values)}')
                    targets[f'{name} on {target}'] = values
        game = replay(Path(tmp), jar)
    for index, ((name, method, expr), ref, got, java_result) in enumerate(zip(probes, expected, actual, java_client, strict=True)):
        for param in ['Rectangle', 'Vector2']:
            method = method.replace(param, PACKAGE + param)
        item = api[PACKAGE + name + '#' + method]
        measured = {target: values[index] for target, values in targets.items()}
        passed = equal(got, ref) and equal(java_result, ref) and all(equal(value, ref) for value in measured.values())
        item.setdefault('cases', []).append(dict(expression=expr, expected=ref, typescript=got, java=java_result, targets=measured, passed=passed))
        if item['status'] != 'failing':
            item['status'] = 'passing' if passed else 'failing'
    counts = Counter(entry['status'] for entry in api.values())
    report = dict(version=VERSION, sha256=SHA, scope='gdx core', packages=packages,
                  totals=counts, replay=game, declarations=list(api.values()), rendering='unmeasured', platforms='unmeasured')
    if args.suite:
        report = suite_data(api, game)
    if args.output:
        if args.output.resolve().is_relative_to(ROOT):
            parser.error('--output must be outside the checkout')
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(report, indent=2) + '\n')
    if args.suite:
        return int(bool(game['mismatches']))
    if args.json:
        print(json.dumps(report))
    else:
        print(f'libGDX {VERSION} core, {len(packages)} packages, {len(probes)} cases per frontend (TypeScript and Java)')
        for kind in ['type', 'nested', 'constructor', 'field', 'method']:
            group = Counter(entry['status'] for entry in api.values() if entry['kind'] == kind)
            print(f"{kind:12} {group['passing']} passing, {group['failing']} failing, {group['untested']} untested")
        for entry in api.values():
            if entry['status'] == 'failing':
                print(entry['signature'], entry['cases'])
        print(f"Petal Catch, {game['ticks']} ticks, {game['checkpoints']} checkpoints per client, "
              f"{len(game['mismatches'])} differences")
        if game['mismatches']:
            print(game['mismatches'][0])
        print('Rendering, platform backends and extensions are outside this score.')
    return int(bool(game['mismatches'] or counts['failing'] or (args.require_complete and counts['untested'])))


if __name__ == '__main__':
    raise SystemExit(main())
