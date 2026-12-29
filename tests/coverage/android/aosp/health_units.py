"""Compare Health Connect units and exercise goals with the complete API 37 value classes."""
import json
from pathlib import Path
import re
import sys

import value_classes as values

PACKAGE = 'android/health/connect/datatypes/units/'
UNITS = ('BloodGlucose', 'Energy', 'Length', 'Mass', 'Percentage', 'Power', 'Pressure',
         'Velocity', 'Temperature', 'TemperatureDelta', 'Volume')


def generate_units(archive, platform):
    files, probes = {}, {}
    methods = {}
    for kind in UNITS:
        owner = PACKAGE + kind
        api = values.members(platform.read(owner + '.class'), owner)
        factory, = [key.split('#')[1].split('(')[0] for key in api if '#from' in key]
        getter, = [key.split('#')[1].split('(')[0] for key in api if '#get' in key]
        methods[kind] = factory, getter, api
    for start in range(0, len(UNITS), 4):
        group = UNITS[start:start+4]
        name = 'HealthUnits' + str(start)
        ids = []
        lines = [f'import {PACKAGE.replace("/", ".")}{kind};' for kind in group]
        lines.append(f'public class {name} {{ public static void main(String[] args) {{')
        for index, kind in enumerate(group):
            owner = PACKAGE + kind
            body = archive.read('src/' + owner + '.java').decode()
            body = re.sub(r'^import android\.annotation\.(NonNull|FlaggedApi);\n|^@FlaggedApi\("[\w.]+"\)\n',
                          '', body, flags=re.M)
            files[owner] = body.replace('@NonNull', '')
            factory, getter, api = methods[kind]
            members = [f'{factory}(D)L{owner};', getter + '()D', f'compareTo(L{owner};)I',
                       'equals(Ljava/lang/Object;)Z', 'hashCode()I', 'toString()Ljava/lang/String;']
            keys = [owner + '#' + method for method in members]
            if set(keys) != api:
                raise ValueError('Unexpected unit methods for ' + owner)
            ids.extend(keys)
            create = kind + '.' + factory
            # Include both a binary fraction and a decimal fraction, with nonzero
            # low mantissa bits. Signed zeros compare differently but are equal.
            lines.append('{')
            for var, number in [('a', '-12.25'), ('b', '0.1'), ('z', '0.0'), ('neg', '-0.0'),
                                ('nan', 'Double.NaN'), ('inf', 'Double.POSITIVE_INFINITY')]:
                lines.append(f'{kind} {var} = {create}({number});')
            other = group[(index + 1) % len(group)]
            other_factory = methods[other][0]
            for items in [[f'a.{getter}()', f'b.{getter}()', f'{create}(42.0).{getter}()'],
                          [f'neg.{getter}()', f'nan.{getter}()', f'inf.{getter}()'],
                          ['a.compareTo(b)', 'b.compareTo(a)', 'a.compareTo(a)', 'neg.compareTo(z)',
                           'nan.compareTo(inf)', 'nan.compareTo(nan)', 'inf.compareTo(nan)'],
                          [f'a.equals({create}(-12.25))', 'a.equals(b)', 'a.equals(null)', 'a.equals("x")',
                           'neg.equals(z)', 'nan.equals(nan)', f'nan.equals({create}(Double.NaN))',
                           f'a.equals({other}.{other_factory}(-12.25))'],
                          ['a.hashCode()', 'b.hashCode()', 'neg.hashCode()', 'z.hashCode()', 'nan.hashCode()',
                           'inf.hashCode()'],
                          ['a.toString()', 'b.toString()', 'neg.toString()', 'nan.toString()', 'inf.toString()',
                           f'{create}(10000000.0).toString()', f'{create}(0.00025).toString()']]:
                lines.append('System.out.println(' + ' + "/" + '.join(items) + ');')
            lines.append('}')
        probes[name] = dict(ids=ids, source='\n'.join([*lines, '}}', '']))
    return files, probes


DATATYPES = 'android/health/connect/datatypes/'
# A second value for each argument separately distinguishes equality on just
# one bound from equality on the complete pair. Keep the two UnknownGoals apart.
GOALS = {
    'ExerciseCompletionGoal': {
        'DistanceGoal': [('Distance', 'Length', 'meters(123.5)', 'meters(0.25)')],
        'DistanceWithVariableRestGoal': [('Distance', 'Length', 'meters(20)', 'meters(21)'),
                                         ('Duration', 'Duration', 'Duration.ofMillis(-1234)', 'Duration.ZERO')],
        'StepsGoal': [('Steps', 'int', '2147483647', '-13')],
        'DurationGoal': [('Duration', 'Duration', 'Duration.ofSeconds(4294967301L, 99)', 'Duration.ofSeconds(5, 98)')],
        'RepetitionsGoal': [('Repetitions', 'int', '7', '12')],
        'TotalCaloriesBurnedGoal': [('TotalCalories', 'Energy', 'calories(10.25)', 'calories(10.5)')],
        'ActiveCaloriesBurnedGoal': [('ActiveCalories', 'Energy', 'calories(10.25)', 'calories(10.5)')],
        'UnknownGoal': [], 'UnspecifiedGoal': [],
    },
    'ExercisePerformanceGoal': {
        'PowerGoal': [('MinPower', 'Power', 'watts(25)', 'watts(26)'), ('MaxPower', 'Power', 'watts(0.1)', 'watts(0.5)')],
        'SpeedGoal': [('MinSpeed', 'Velocity', 'speed(0.25)', 'speed(-1)'), ('MaxSpeed', 'Velocity', 'speed(13)', 'speed(12)')],
        'CadenceGoal': [('MinRpm', 'double', '-0.0', '0.5'), ('MaxRpm', 'double', '92.25', '91.5')],
        'HeartRateGoal': [('MinBpm', 'int', '65', '66'), ('MaxBpm', 'int', '170', '180')],
        'WeightGoal': [('Mass', 'Mass', 'grams(500.25)', 'grams(500.5)')],
        'RateOfPerceivedExertionGoal': [('Rpe', 'int', '10', '0')],
        'UnknownGoal': [], 'AmrapGoal': [],
    },
}

HELPERS = {
    'ExerciseCompletionGoal': '''    static Length meters(double v) { return Length.fromMeters(v); }
    static Energy calories(double v) { return Energy.fromCalories(v); }
    static int exercise() {
        int sum = 0;
        for (int i = 0; i < 256; i++) {
            DistanceWithVariableRestGoal g = new DistanceWithVariableRestGoal(meters(i + 0.5), Duration.ofMillis(i));
            sum += g.hashCode() ^ (int)(g.getDistance().getInMeters() * 4) ^ (int)g.getDuration().toMillis();
        }
        return sum;
    }''',
    'ExercisePerformanceGoal': '''    static Power watts(double v) { return Power.fromWatts(v); }
    static Velocity speed(double v) { return Velocity.fromMetersPerSecond(v); }
    static Mass grams(double v) { return Mass.fromGrams(v); }
    static int exercise() {
        int sum = 0;
        for (int i = 0; i < 256; i++) {
            HeartRateGoal g = new HeartRateGoal(i, i + 32);
            sum += g.hashCode() ^ (g.getMinBpm() * 3) ^ g.getMaxBpm();
        }
        return sum;
    }''',
}


def generate_goals(archive, platform):
    files, probes = {}, {}
    for outer, nested in GOALS.items():
        base = DATATYPES + outer
        body = archive.read('src/' + base + '.java').decode()
        files[base] = re.sub(r'import android\.annotation\.(?:NonNull|Nullable|FlaggedApi);|'
                             r'@FlaggedApi\("com.android.healthconnect.flags.training_plans"\)|@NonNull|@Nullable', '', body)
        name = outer + 's'
        ids = []
        objects = sorted({t for fields in nested.values() for _, t, _, _ in fields if t not in ('int', 'double')})
        lines = [f'import android.health.connect.datatypes.{outer}.*;', 'import android.health.connect.datatypes.units.*;',
                 'import java.time.Duration;', f'public class {name} {{', HELPERS[outer],
                 *(f'    static String show{t}({t} v) {{ return v.toString(); }}' for t in objects),
                 '    static boolean same(Object a, Object b) { return a == b; }',
                 '    public static void main(String[] args) {']
        singles = [kind for kind, fields in nested.items() if not fields]
        for kind, fields in nested.items():
            owner = base + '$' + kind
            api = values.members(platform.read(owner + '.class'), owner)
            names = ['<init>', *('get' + field[0] for field in fields), 'equals', 'hashCode'] if fields else ['INSTANCE']
            by_name = {re.split(r'[:(]', key.split('#')[1])[0]: key for key in api}
            if len(api) != len(names) or set(names) != by_name.keys():
                raise ValueError('Unexpected exercise goal surface for ' + owner)
            ids.extend(by_name[method] for method in names)
            if not fields:
                other = singles[1 - singles.index(kind)]
                lines.append(f'        System.out.println(same({kind}.INSTANCE, {kind}.INSTANCE) + "/" + '
                             f'same({kind}.INSTANCE, {other}.INSTANCE) + "/" + same({kind}.INSTANCE, null));')
                continue
            lines.append('        {')
            args = [f'v{i}' for i in range(len(fields))]
            for arg, (_, typ, value, _) in zip(args, fields):
                lines.append(f'            {typ} {arg} = {value};')
            lines.append(f'            {kind} g = new {kind}({", ".join(args)});')
            init = 'same(g, g) + "/" + same(g, new ' + kind + '(' + ', '.join(args) + '))'
            if kind == next(iter(nested)):
                init += ' + "/" + exercise()'
            lines.append(f'            System.out.println({init});')
            eq = ['g.equals(g)', 'g.equals(null)', 'g.equals("other")']
            original = [field[2] for field in fields]
            eq.append(f'g.equals(new {kind}({", ".join(original)}))')
            for i, (field, typ, _, different) in enumerate(fields):
                getter = f'g.get{field}()'
                expr = getter if typ in ('int', 'double') else f'same({args[i]}, {getter}) + "/" + show{typ}({getter})'
                lines.append(f'            System.out.println({expr});')
                changed = original.copy()
                changed[i] = different
                eq.append(f'g.equals(new {kind}({", ".join(changed)}))')
            lines.append('            System.out.println(' + ' + "/" + '.join(eq) + ');')
            lines.extend(['            System.out.println(g.hashCode());', '        }'])
        probes[name] = dict(ids=ids, source='\n'.join([*lines, '    }', '}', '']))
    return files, probes


def generate(archive, platform):
    files, probes = generate_units(archive, platform)
    goals, callers = generate_goals(archive, platform)
    return {**files, **goals}, {**probes, **callers}


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
