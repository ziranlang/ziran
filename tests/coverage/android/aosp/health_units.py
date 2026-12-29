"""Compare Health Connect units, goals, exercise data and record samples with pinned API 37 sources."""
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


# The hidden TimeInterval stores exact Instants but compares millisecond values.
# Keep that implementation and the Android validation methods in the reference.
def record_sources(archive):
    def extract(name, *ranges):
        lines = archive.read('src/android/health/connect/' + name + '.java').decode().splitlines(keepends=True)
        body = ''.join(''.join(lines[a - 1:b]) for a, b in ranges)
        return re.sub(r'@(?:ExerciseSegmentType\.ExerciseSegmentTypes|StageType\.StageTypes|FlaggedApi|FloatRange|IntRange|NonNull|Nullable)'
                      r'(?:\([^)]*\))?', '', body)

    base = 'package android.health.connect.datatypes; import java.time.Instant; import java.util.Objects;\n'
    imports = base + ('import android.health.connect.datatypes.units.*;\n'
                      'import android.health.connect.datatypes.validation.ValidationUtils;\n')
    files = {
        DATATYPES + 'TimeInterval': base + extract('datatypes/TimeInterval', (31, 93)),
        DATATYPES + 'validation/ValidationUtils': (
            'package android.health.connect.datatypes.validation; import java.util.Set; public final class ValidationUtils {\n' +
            extract('datatypes/validation/ValidationUtils', (33, 33), (49, 80), (90, 95), (119, 130)) + '}\n'),
        DATATYPES + 'ExerciseLap': imports + extract('datatypes/ExerciseLap', (36, 102), (119, 155)),
        DATATYPES + 'ExerciseSegment': (imports + extract('datatypes/ExerciseSegment', (44, 44)) +
                                        extract('Constants', (31, 31), (34, 34)) +
                                        extract('datatypes/ExerciseSegment', (45, 224), (249, 424))),
        DATATYPES + 'ExerciseRoute': (
            imports + 'public final class ExerciseRoute { public static final class Location {\n' +
            extract('datatypes/ExerciseRoute', (111, 121), (167, 243), (267, 293), (315, 393))
            .replace('@Override\n        public int describeContents()', 'public int describeContents()')),
    }
    for outer, _, first, last, *_ in SAMPLES:
        files[DATATYPES + outer] = (imports + 'import static java.util.Objects.requireNonNull;\n' +
                                   f'public final class {outer} {{\n' + extract('datatypes/' + outer, (first, last)) + '}\n')
    files[DATATYPES + 'SleepSessionRecord'] = (
        base + 'import java.util.Set;\nimport static android.health.connect.datatypes.validation.ValidationUtils.validateIntDefValue;\n'
        'public final class SleepSessionRecord {\n' + extract('datatypes/SleepSessionRecord', (147, 204), (213, 261)) + '}}\n')
    return files


# Each entry has a unique public method name on its value or builder. Check
# the descriptor against both the SDK class and the actual javac invocation.
EXERCISES = {
    'ExerciseLap': ('''ExerciseLap lap = new ExerciseLap.Builder(start, end).setLength(meters(i + 0.5)).build();
            sum += (int)(distance(lap.getLength()) * 2);''', [
        ('Builder.<init>', 'ExerciseLap.Builder b = new ExerciseLap.Builder(start, end);', 'same(b.build().getLength(), null)'),
        ('Builder.setLength', 'Length length = meters(321.5);', 'same(b, b.setLength(length))'),
        ('Builder.build', 'ExerciseLap lap = b.build();', 'same(lap, b.build())'),
        ('getStartTime', '', 'lap.getStartTime().toEpochMilli()'),
        ('getEndTime', '', 'lap.getEndTime().toEpochMilli()'),
        ('getLength', 'b.setLength(meters(2));', 'distance(lap.getLength())'),
        ('equals', '', 'lap.equals(b.build()) + "/" + lap.equals(b.setLength(length).build())'),
        ('hashCode', '', 'lap.hashCode()'),
    ]),
    'ExerciseSegment': ('''ExerciseSegment segment = new ExerciseSegment.Builder(start, end, 3)
                .setSetIndex(i).setRepetitionsCount(i + 3).setRateOfPerceivedExertion(4.5f).build();
            sum += segment.getSetIndex() + segment.getRepetitionsCount() + (int)segment.getRateOfPerceivedExertion();''', [
        ('Builder.<init>', 'ExerciseSegment.Builder b = new ExerciseSegment.Builder(start, end, 7);',
         'b.build().getRepetitionsCount()'),
        ('Builder.setRepetitionsCount', '', 'same(b, b.setRepetitionsCount(12))'),
        ('Builder.setSetIndex', '', 'same(b, b.setSetIndex(0))'),
        ('Builder.setWeight', '', 'same(b, b.setWeight(grams(2300.5)))'),
        ('Builder.setRateOfPerceivedExertion', '', 'same(b, b.setRateOfPerceivedExertion(8.25f))'),
        ('Builder.build', 'ExerciseSegment s = b.build();', 'same(s, b.build())'),
        ('getSegmentType', '', 's.getSegmentType()'), ('getRepetitionsCount', '', 's.getRepetitionsCount()'),
        ('getStartTime', '', 's.getStartTime().toEpochMilli()'), ('getEndTime', '', 's.getEndTime().toEpochMilli()'),
        ('hasSetIndex', '', 's.hasSetIndex()'), ('getSetIndex', '', 's.getSetIndex()'),
        ('hasRateOfPerceivedExertion', '', 's.hasRateOfPerceivedExertion()'),
        ('getRateOfPerceivedExertion', '', 's.getRateOfPerceivedExertion()'),
        ('hashCode', '', 's.hashCode() + "/" + new ExerciseSegment.Builder(start, end, 7).build().hashCode()'),
        ('Builder.clearWeight', 'ExerciseSegment other = b.build();', 'same(b.clearWeight().build().getWeight(), null)'),
        ('getWeight', '', 'weight(s.getWeight())'),
        ('Builder.clearSetIndex', '', 'b.clearSetIndex().build().hasSetIndex()'),
        ('Builder.clearRateOfPerceivedExertion', '', 'b.clearRateOfPerceivedExertion().build().hasRateOfPerceivedExertion()'),
        ('equals', '', 's.equals(other) + "/" + s.equals(b.build())'),
    ]),
    'ExerciseRoute$Location': ('''Location p = new Location.Builder(start, 0.125, -65.25).setAltitude(meters(i - 50)).build();
            sum += (int)distance(p.getAltitude()) + (int)p.getLongitude();''', [
        ('Builder.<init>', 'Location.Builder b = new Location.Builder(start, -25.25, -57.5);',
         'same(b.build().getAltitude(), null)'),
        ('Builder.setHorizontalAccuracy', '', 'same(b, b.setHorizontalAccuracy(meters(2.25)))'),
        ('Builder.setVerticalAccuracy', '', 'same(b, b.setVerticalAccuracy(meters(3.75)))'),
        ('Builder.setAltitude', '', 'same(b, b.setAltitude(meters(-15.5)))'),
        ('Builder.build', 'Location p = b.build();', 'same(p, b.build())'),
        ('getTime', '', 'p.getTime().toEpochMilli()'), ('getLatitude', '', 'p.getLatitude()'),
        ('getLongitude', '', 'p.getLongitude()'), ('getHorizontalAccuracy', '', 'distance(p.getHorizontalAccuracy())'),
        ('getVerticalAccuracy', '', 'distance(p.getVerticalAccuracy())'),
        ('getAltitude', '', 'distance(p.getAltitude())'),
        ('equals', '', 'p.equals(b.build()) + "/" + p.equals(b.setAltitude(meters(10)).build())'),
        ('describeContents', '', 'p.describeContents()'), ('hashCode', '', 'p.hashCode()'),
    ]),
}


def exercise_probes(platform):
    probes = {}
    for kind, (loop, cases) in EXERCISES.items():
        name = kind.replace('$', '') + 's'
        # Keep unit calls in helpers, as in the goal probes. The exercise-only
        # measurement checks main against just the exercise SDK descriptors.
        helpers = ('''    static Mass grams(double v) { return Mass.fromGrams(v); }
    static double weight(Mass m) { return m.getInGrams(); }''' if kind == 'ExerciseSegment' else
                   '''    static Length meters(double v) { return Length.fromMeters(v); }
    static double distance(Length x) { return x.getInMeters(); }''')
        ids = []
        lines = [f'''import android.health.connect.datatypes.{kind.replace('$', '.')};
import android.health.connect.datatypes.units.*;
import java.time.Instant;
public class {name} {{
{helpers}
    static boolean same(Object a, Object b) {{ return a == b; }}
    static int exercise(Instant start, Instant end) {{
        int sum = 0;
        for (int i = 0; i < 256; i++) {{
            {loop}
        }}
        return sum;
    }}
    public static void main(String[] args) {{
        Instant start = Instant.ofEpochMilli(-1234);
        Instant end = Instant.ofEpochMilli(65555);''']
        for method, setup, expr in cases:
            owner = DATATYPES + kind + ('$Builder' if method.startswith('Builder.') else '')
            api = values.members(platform.read(owner + '.class'), owner)
            key, = (key for key in api if key.startswith(owner + '#' + method.split('.')[-1] + '('))
            ids.append(key)
            if setup:
                lines.append('        ' + setup)
            if len(ids) == len(cases):
                expr += ' + "/" + exercise(start, end)'
            lines.append(f'        System.out.println({expr});')
        probes[name] = dict(ids=ids, source='\n'.join([*lines, '    }', '}', '']))
    return probes


# Entire nested sample classes, including their non-SDK validating constructors.
# The cycling cadence class also depends on an unavailable system flag.
SAMPLES = [
    ('HeartRateRecord', 'HeartRateSample', 143, 214, 'getBeatsPerMinute', '80L', '1 + i % 300', ''),
    ('StepsCadenceRecord', 'StepsCadenceRecordSample', 121, 192, 'getRate', '80.5', 'i + 0.25', ''),
    ('PowerRecord', 'PowerRecordSample', 90, 162, 'getPower', 'Power.fromWatts(240.5)',
     'Power.fromWatts(i + 0.75)', '.getInWatts()'),
    ('SpeedRecord', 'SpeedRecordSample', 122, 195, 'getSpeed', 'Velocity.fromMetersPerSecond(7.25)',
     'Velocity.fromMetersPerSecond(i + 1.5)', '.getInMetersPerSecond()'),
    ('SkinTemperatureRecord', 'Delta', 233, 297, 'getDelta', 'TemperatureDelta.fromCelsius(-3.5)',
     'TemperatureDelta.fromCelsius(i % 60 - 29.5)', '.getInCelsius()'),
]


def sample_probes(platform):
    def members(outer, nested, *getters):
        owner = DATATYPES + outer + '$' + nested
        api = values.members(platform.read(owner + '.class'), owner)
        methods = {key.split('#')[1].split('(')[0]: key for key in api}
        ids = [methods[key] for key in ('<init>', *getters, 'equals', 'hashCode')]
        if set(ids) != api:
            raise ValueError('Unexpected SDK sample members for ' + owner)
        return ids

    def caller(name, imports, ids, loop, main, result, helpers=()):
        lines = [*(f'import android.health.connect.datatypes.{owner};' for owner in imports),
                 'import android.health.connect.datatypes.units.*;', 'import java.time.Instant;',
                 f'public class {name} {{', '    static boolean same(Object a, Object b) { return a == b; }',
                 *helpers, '    static int exercise(Instant a, Instant b) {', '        int sum = 0;',
                 '        for (int i = 0; i < 256; i++) {', *('            ' + line for line in loop),
                 '        }', '        return sum;', '    }', '    public static void main(String[] args) {',
                 '        Instant a = Instant.ofEpochSecond(-2, 123456789);', '        Instant b = Instant.ofEpochMilli(4321);']
        lines.extend('        ' + line for line in main)
        lines.append('        System.out.println(' + result + '.hashCode() + "/" + exercise(a, b));')
        return dict(ids=ids, source='\n'.join([*lines, '    }', '}', '']))

    probes = {}
    for name, group in [('RateSamples', SAMPLES[:2]), ('UnitSamples', SAMPLES[2:])]:
        imports, ids, loop, main, helpers = [], [], [], [], []
        for i, (outer, nested, _, _, getter, fixed, varying, read) in enumerate(group):
            imports.append(outer + '.' + nested)
            ids.extend(members(outer, nested, getter, 'getTime'))
            var = f's{i}'
            loop.extend([f'{nested} {var} = new {nested}({varying}, a);', f'sum += (int){var}.{getter}(){read};'])
            # Keep unit factory and accessor calls outside main. The standalone
            # cost run verifies only the SDK descriptors of the record values.
            reading = f'{var}.{getter}()'
            if read:
                unit = fixed.split('.')[0]
                helpers.extend([f'    static {unit} value{i}() {{ return {fixed}; }}',
                                f'    static double read{i}({unit} v) {{ return v{read}; }}'])
                fixed = f'value{i}()'
                reading = f'read{i}({reading})'
            main.extend([f'{nested} {var} = new {nested}({fixed}, a);',
                         f'System.out.println(same({var}, new {nested}({fixed}, a)));',
                         f'System.out.println({reading});',
                         f'System.out.println({var}.getTime().getNano());',
                         f'System.out.println({var}.equals(new {nested}({fixed}, a)) + "/" + '
                         f'{var}.equals(new {nested}({fixed}, b)) + "/" + {var}.equals(null));'])
            if i < len(group) - 1:
                main.append(f'System.out.println({var}.hashCode());')
        probes[name] = caller(name, imports, ids, loop, main, var, helpers)
    ids = members('SleepSessionRecord', 'Stage', 'getStartTime', 'getEndTime', 'getType')
    probes['SleepStages'] = caller('SleepStages', ['SleepSessionRecord.Stage'], ids,
        ['Stage stage = new Stage(a, b, i % 8);', 'sum += stage.getType();'],
        ['Stage stage = new Stage(a, b, 3);', 'System.out.println(same(stage, new Stage(a, b, 3)));',
         'System.out.println(stage.getStartTime().getNano());', 'System.out.println(stage.getEndTime().toEpochMilli());',
         'System.out.println(stage.getType());',
         'System.out.println(stage.equals(new Stage(a, b, 3)) + "/" + stage.equals(new Stage(a, b, 4)));'], 'stage')
    return probes


def generate(archive, platform):
    files, probes = generate_units(archive, platform)
    goals, callers = generate_goals(archive, platform)
    return ({**files, **goals, **record_sources(archive)},
            {**probes, **callers, **exercise_probes(platform), **sample_probes(platform)})


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
