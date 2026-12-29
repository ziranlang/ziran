"""Compare pure Health Connect unit methods with the complete API 37 value classes."""
import json
from pathlib import Path
import re
import sys

import value_classes as values

PACKAGE = 'android/health/connect/datatypes/units/'
UNITS = ('BloodGlucose', 'Energy', 'Length', 'Mass', 'Percentage', 'Power', 'Pressure',
         'Velocity', 'Temperature', 'TemperatureDelta', 'Volume')


def generate(archive, platform):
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


if __name__ == '__main__':
    print(json.dumps(values.build(Path(sys.argv[1]).resolve(), generate)))
