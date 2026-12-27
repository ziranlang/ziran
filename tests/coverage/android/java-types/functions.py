"""Exercise abstract SDK methods through Java lambda receivers."""

import json
from pathlib import Path
import sys
import zipfile

import java_types

run = java_types.run
NAME = 'AndroidFunctions'


def declarations(jar):
    methods = {}
    with zipfile.ZipFile(jar) as sdk:
        for path in sorted(sdk.namelist()):
            if not path.startswith('java/util/function/') or not path.endswith('.class'):
                continue
            access, owner, _, members = run.parse_class(sdk.read(path), path)
            if not run.visible(access) or not access & 0x0200:  # ACC_INTERFACE
                continue
            for flags, name, desc in members:
                if not run.visible(flags) or flags & run.ACC_BRIDGE or not flags & 0x0400:
                    continue
                if owner in methods:
                    raise ValueError(f'Multiple abstract methods on {owner}')
                methods[owner] = name.decode('ascii'), desc.decode('ascii')
    return methods


# Both input pairs have the same logical values across primitive and generic
# signatures. A plain 32-bit conversion loses the high bit or the fraction.
INPUTS = {
    'T': (('"acorn"', '"hi"'), ('"a"', '"bike"')),
    'I': (('5', '2'), ('1', '4')),
    'D': (('5.5', '2.5'), ('1.5', '4.5')),
    'J': (('4294967301L', '4294967298L'), ('4294967297L', '4294967300L')),
}


def operand(kind, name):
    return {
        'T': f'{name}.length()',
        'I': name,
        'D': f'(((int)({name}*2)-1)/2)',
        'J': f'({name} > 4294967296L ? (int)({name}-4294967296L) : -99)',
    }[kind]


def check(owner, name, desc, index):
    args, result = desc.replace('Ljava/lang/Object;', 'T')[1:].split(')')
    interface = owner.replace('/', '.')
    generic = (args + result).count('T')
    if generic:
        interface += '<' + ','.join(['String'] * generic) + '>'
    params = ('()', 'x', '(x,y)')[len(args)]
    declaration = f'{interface} fn{index} = {params} -> '
    calls = []
    for sample in range(2):
        values = [INPUTS[kind][sample][i] for i, kind in enumerate(args)]
        calls.append(f'fn{index}.{name}({",".join(values)})')

    # Asymmetric arithmetic and two distinct calls detect swapped arguments,
    # incorrect captures and consumers which lose a previous mutation.
    terms = [operand(kind, var) for var, kind in zip('xy', args)]
    expression = terms[0] + '*3' if terms else '37'
    if len(terms) == 2:
        expression += '-' + terms[1]
    expected = ((37, 37), (15, 3), (13, -1))[len(args)]
    if result == 'V':
        seen = f'seen{index}'
        return [f'int[] {seen} = new int[]{{0}};',
                declaration + f'{{ {seen}[0] = {seen}[0]*7 + {expression}; }};',
                f'{calls[0]};', f'{calls[1]};',
                f'System.out.println({seen}[0] == {expected[0]*7 + expected[1]});']
    if result == 'T':
        expression = f'"v=" + ({expression})'
        checks = [f'"v={n}".equals({call})' for call, n in zip(calls, expected)]
    elif result == 'Z':
        expression = expression + ' > 7' if args else 'true'
        checks = [calls[0], '!' + calls[1]] if args else [calls[0]]
    else:
        if result == 'J':
            expression += ' + 4294967296L'
            expected = [f'{n + 4294967296}L' for n in expected]
        elif result == 'D':
            expression += ' + 0.25'
            expected = [n + 0.25 for n in expected]
        elif result != 'I':
            raise ValueError(f'Unsupported return type on {owner}')
        checks = [f'{call} == {n}' for call, n in zip(calls, expected)]
    return [declaration + expression + ';', f'System.out.println({" && ".join(checks)});']


# Additional interfaces with distinct signatures. Require every declared
# abstract descriptor to match before patching the selected SDK classes.
EXTRA = {
    'java/util/Comparator': (
        ('compare(Ljava/lang/Object;Ljava/lang/Object;)I', 'equals(Ljava/lang/Object;)Z'),
        '''java.util.Comparator<String> compare = (a,b) -> a.length()-b.length();
java.util.Comparator<String> reverse = (a,b) -> b.length()-a.length();
System.out.println(compare.compare("west", "a") == 3 && compare.compare("ab", "pq") == 0 && compare.compare("x", "more") == -3);
System.out.println(compare.equals(compare) && !compare.equals(null) && !compare.equals(reverse));'''),
    'java/util/logging/Filter': (
        ('isLoggable(Ljava/util/logging/LogRecord;)Z',),
        '''int[] filtered = new int[]{0};
java.util.logging.Filter filter = item -> { filtered[0] += 1; return item == null && filtered[0] == 1; };
System.out.println(filter.isLoggable(null) && !filter.isLoggable(null) && filtered[0] == 2);'''),
    'java/beans/PropertyChangeListener': (
        ('propertyChange(Ljava/beans/PropertyChangeEvent;)V',),
        '''int[] received = new int[]{1};
java.beans.PropertyChangeListener listener = evt -> { received[0] = (evt == null) ? received[0]*3 : 0; };
listener.propertyChange(null);
listener.propertyChange(null);
System.out.println(received[0] == 9);'''),
    'java/lang/Runnable': (
        ('run()V',),
        '''int[] runs = new int[]{1};
java.lang.Runnable task = () -> { runs[0] = runs[0] * 3; };
task.run();
task.run();
System.out.println(runs[0] == 9);'''),
    'java/util/concurrent/Callable': (
        ('call()Ljava/lang/Object;',),
        '''int[] calls = new int[]{1};
java.util.concurrent.Callable<String> callable = () -> { calls[0] = calls[0] * 3; return "count" + calls[0]; };
System.out.println("count3".equals(callable.call()) && "count9".equals(callable.call()));'''),
}


def additional(jar):
    with zipfile.ZipFile(jar) as sdk:
        for owner, (methods, body) in EXTRA.items():
            path = owner + '.class'
            access, actual, _, members = run.parse_class(sdk.read(path), path)
            declared = {(name + desc).decode('ascii') for flags, name, desc in members
                        if run.visible(flags) and flags & 0x0400 and not flags & run.ACC_BRIDGE}
            if (actual != owner or not run.visible(access) or not access & 0x0200
                    or declared != set(methods) or body.count('System.out.println(') != len(methods)):
                raise ValueError(f'Unexpected SDK methods on {owner}')
            yield [owner + '#' + method for method in methods], body.splitlines()


def prepare(directory):
    pin = run.load_pin()
    jar = run.resolve_jar(pin)
    if run.sha256_of(jar) != pin['sha256']:
        raise ValueError('Unpinned Android SDK')
    methods = declarations(jar)
    jar, rows = java_types.prepare(directory, methods.keys() | EXTRA.keys())
    ids = []
    source = [f'public class {NAME} {{', '  public static void main(String[] args) throws Exception {']
    for i, (owner, (name, desc)) in enumerate(methods.items()):
        ids.append(f'{owner}#{name}{desc}')
        source.extend('    ' + line for line in check(owner, name, desc, i))
    for keys, lines in additional(jar):
        ids.extend(keys)
        source.extend('    ' + line for line in lines)
    probe = dict(name=NAME, ids=ids, source='\n'.join(source + ['  }', '}', '']))
    return jar, rows, probe


if __name__ == '__main__':
    jar, rows, probe = prepare(Path(sys.argv[1]))
    modules = {row['id']: row['module'] for row in rows}
    print(json.dumps(dict(jar=str(jar), modules=modules, probe=probe)))
