"""Functions made at random that test, change and read variables and members with a union
type, for narrowed_values.py. Helpers change the same places, directly or through each
other, between the test and the use."""
import json
import random
import re
import subprocess

TYPES = ['number | string', 'number | null', 'string | null', 'number | string | null',
         'number | undefined', '{ v: number } | null', 'boolean | number']
VALUES = {'number': ['0', '1', '2.5', 'n'], 'string': ['""', '"a"', '"b" + n'], 'null': ['null'],
          'undefined': ['undefined'], '{ v: number }': ['{ v: 1 }'], 'boolean': ['true', 'false']}
TESTS = {'number': 'typeof {p} === "number"', 'string': 'typeof {p} === "string"', 'null': '{p} === null',
         'undefined': '{p} === undefined', '{ v: number }': '{p}', 'boolean': 'typeof {p} === "boolean"'}
# What only the narrowed type allows, or where the compiler can use it.
USES = {'number': ['{p} + 1', '{p} * 2', '-{p}', '{p} < 2', '{p} == null', '{p} | 0'],
        'string': ['{p} + 1', '{p} < "b"', '{p}.length', '{p} == null', '{p} + "c"'],
        'null': ['{p} == null', '{p} === null', '`${{{p}}}`', '{p} ?? 5'],
        'undefined': ['{p} == null', '{p} === undefined', '{p} ?? 5'],
        '{ v: number }': ['{p}.v + 1', '{p} == null', '!{p}'], 'boolean': ['{p} == null', '!{p}', '{p} ? 1 : 2']}
HEAD = '''let left = 0;
function budget(): void { if (left-- < 0) throw new Error("budget"); }
function c(): boolean { return left % 2 === 0; }
'''
FUNCTION_LINE = HEAD.count('\n') + 1


class Maker:
    def __init__(self, seed):
        self.random = random.Random(seed)
        self.depth = self.loop = self.names = self.helper = 0

    def pick(self, *items):
        return self.random.choice(items)

    def value(self, type_):
        return self.pick(*VALUES[self.pick(*type_.split(' | '))])

    def read(self, p, type_):
        items = ['typeof {p}', '{p} === null', '{p} == null', '{p} ? 1 : 2', '{p} === undefined', '!{p}']
        items += (['{p} ? {p}.v + 1 : 0', '{p}?.v'] if '{' in type_ else
                  ['{p} ?? 7', '`${{{p}}}`', '{p}', 'typeof {p} === "number" ? {p} + 1 : 0',
                   'typeof {p} === "string" ? {p}.length : -1'])
        return self.pick(*items).format(p=p)

    def condition(self):
        if self.random.random() < .3:
            return self.pick('n > 1', 'c()', 'n % 2 === 0')
        p, _ = self.pick(*self.places)
        test = self.pick('{p} === null', '{p} !== null', '{p} == null', '{p} != null', 'typeof {p} === "number"',
                         'typeof {p} !== "string"', 'typeof {p} === "string"', '{p}', '!{p}', '{p} === undefined').format(p=p)
        return test + (self.pick(' && ', ' || ') + self.pick('c()', 'n > 0') if self.random.random() < .2 else '')

    def call(self):
        return self.pick(*self.calls) + '();'

    def block(self, most):
        self.depth += 1
        body = ' '.join(self.statement() for _ in range(self.random.randint(1, most)))
        self.depth -= 1
        return '{ ' + body + ' }'

    def outside(self, make):
        """What MAKE gives where no break or continue may leave."""
        loop, self.loop = self.loop, 0
        text = make()
        self.loop = loop
        return text

    def narrowed(self):
        """A value of a known type, then other code, then what only that type allows."""
        p, type_ = self.pick(*self.places)
        kind = self.pick(*type_.split(' | '))
        uses = [use.format(p=p) for use in USES[kind]]
        between = self.pick(self.call(), self.statement() if self.depth < 3 else 'quiet();',
                            f'for (const q of [1, 2]) {{ out.push({self.pick(*uses)}); {self.call()} }}',
                            f'if (n > 1) {{ {self.call()} }}',
                            f'try {{ {self.call()} }} catch {{ out.push({self.pick(*uses)}); }}')
        seen = ' '.join(f'out.push({use});' for use in self.random.sample(uses, 2))
        if self.random.random() < .5:
            return f'{p} = {self.pick(*VALUES[kind][-2:])}; {between} {seen}'
        return f'if ({TESTS[kind].format(p=p)}) {{ {between} {seen} }}'

    def leave(self):
        return f'if ({self.condition()}) {{ {self.pick("", self.call())} {self.pick("break", "continue")}; }}'

    def end(self):
        return f'if ({self.condition()}) return;' if self.helper else f'if ({self.condition()}) {{ {self.call()} return out; }}'

    def branch(self):
        text = f'if ({self.condition()}) {self.block(3)}'
        return text + (f' else {self.block(2)}' if self.random.random() < .5 else '')

    def repeat(self):
        self.names += 1
        i, loop, self.loop = f'i{self.names}', self.loop, 1
        head = self.pick(f'let {i} = 0; {i} < 3; {i}++', f'const {i} of [1, 2]', f'const {i} in {{ a: 1, b: 2 }}')
        text = f'for ({head}) {self.block(4)}'
        self.loop = loop
        return text

    def guarded(self):
        return self.outside(lambda: f'try {self.block(3)} catch {self.block(2)}'
                            + (f' finally {self.block(2)}' if self.random.random() < .5 else ''))

    def labelled(self):
        self.names += 1
        label = f'l{self.names}'
        return self.outside(lambda: f'{label}: {{ {self.statement()} if ({self.condition()}) '
                            f'{{ {self.call()} break {label}; }} {self.statement()} }}')

    def choice(self):
        return self.outside(lambda: f'switch (n) {{ case 1: {self.statement()} break; case 2: {self.statement()} '
                            f'{self.pick("", "break;")} default: {self.statement()} }}')

    def statement(self):
        if self.random.random() < .25:
            return self.narrowed()
        p, type_ = self.pick(*self.places)
        kind = self.random.random() * (.62 if self.depth > 3 else 1)
        if kind < .22:
            return f'{p} = {self.value(type_)};'
        if kind < .44:
            return f'out.push({self.read(p, type_)});'
        if kind < .56 or (kind < .60 and not (self.loop and self.depth > 1)):
            return self.call()
        for limit, make in ((.60, self.leave), (.62, self.end), (.80, self.branch), (.90, self.repeat),
                            (.94, self.guarded), (.97, self.labelled)):
            if kind < limit:
                return make()
        return self.choice()

    def function(self, number):
        types = [self.pick(*TYPES) for _ in range(4)]
        places = list(zip(('v0', 'v1', 'o.a', 'o.b'), types))
        text = [f'function t{number}(n: number): unknown[] {{ const out: unknown[] = [];',
                'const quiet = () => { let z = 0; for (let i = 0; i < 2; i++) z += i; return z; };',
                *(f'let {name}: {type_} = {self.value(type_)};' for name, type_ in places[:2]),
                f'const o: {{ a: {types[2]}; b: {types[3]} }} = {{ a: {self.value(types[2])}, b: {self.value(types[3])} }};']
        self.helper, self.depth = 1, 3
        for name, self.calls in ('f', ['quiet']), ('g', ['quiet', 'f']):
            self.places = [self.pick(*places), self.pick(*places)]
            text.append(f'function {name}(): void {{ budget(); {self.statement()} {self.statement()} }}')
        self.helper = self.depth = 0
        self.places, self.calls = places, ['f', 'g', 'f', 'g', 'quiet']
        text += [self.statement() for _ in range(self.random.randint(4, 9))]
        text += [f'out.push({self.read(*place)});' for place in places]
        return ' '.join([*text, 'return out; }'])


def program(functions, numbers):
    """Runs each function three times. Only the kind of an error is compared."""
    return HEAD + '\n'.join(functions[n] for n in numbers) + '\n' + ''.join(
        f'for (const n of [1, 2, 3]) {{ left = 20; let r: unknown; try {{ r = t{number}(n); }} catch (e) {{ r = e instanceof TypeError ? "TypeError" : "Error"; }} '
        f'console.log({number}, n, JSON.stringify(r)); }}\n' for number in numbers)


def compare(root, folder, seed, count):
    """Gives how many of COUNT functions ran and what was wrong with them. Those that tsc
    or this compiler refuses are left out."""
    maker = Maker(seed)
    functions = [maker.function(number) for number in range(count)]
    source, image = folder / 'random.ts', folder / 'random.zx'
    options = {'noEmit': True, 'strict': True, 'target': 'esnext', 'lib': ['esnext', 'dom'], 'types': [],
               'allowUnreachableCode': True}
    (folder / 'tsconfig.json').write_text(json.dumps({'compilerOptions': options, 'files': ['random.ts']}))
    numbers = list(range(count))
    for command in ([root / 'node_modules/.bin/tsc', '-p', folder], [root / 'build/ziran-compile', 'build', source, '-o', image]):
        while True:
            source.write_text(program(functions, numbers))
            result = subprocess.run([str(part) for part in command], capture_output=True, text=True, timeout=600)
            if result.returncode < 0:
                return 0, [f'random functions {seed}: stopped with signal {-result.returncode}']
            if not result.returncode:
                break
            lines = {int(line) - FUNCTION_LINE for line in re.findall(r'random\.ts[(:](\d+)[,:]\d+\)?: (?:error )?TS', result.stdout + result.stderr)}
            kept = [number for index, number in enumerate(numbers) if index not in lines]
            if kept == numbers:
                return 0, [f'random functions {seed}: {(result.stdout + result.stderr)[:600]}']
            numbers = kept
    ran = [subprocess.run([*map(str, command)], capture_output=True, text=True, timeout=600).stdout.splitlines()
           for command in (['node', '--experimental-transform-types', '--no-warnings', source], [root / 'build/ziran-run', image])]
    if len(ran[0]) != 3 * len(numbers) or len(ran[1]) != len(ran[0]):
        return 0, [f'random functions {seed}: {len(ran[1])} lines instead of {3 * len(numbers)}']
    wrong = [(node, ours) for node, ours in zip(*ran) if node != ours]
    return len(numbers), [f'random functions {seed}: gives {ours}\n  instead of {node}\n  {functions[int(node.split()[0])]}' for node, ours in wrong[:3]]
