# Covers: AnnAssign FunctionDef ClassDef
trace = []


def step(name):
    trace.append(name)
    return name


def mark(fn):
    trace.append(fn.__annotations__['return'])
    return fn


x: step('module') = step('value')


@mark
def choose(v: step('arg') = step('default')) -> step('result'):
    temp: step('local') = v
    return temp


class Record:
    item: step('field') = step('initial')
    other: str

    def read(self, value: step('param') = step('default')) -> step('return'):
        return value


class Derived(Record):
    def read(self, value=42):
        return super().read(value) + 1


print(trace)
a = Record()
b = Record()
print(choose(), a.read(), Record.read(b, 9), Derived().read(), trace)
print(__annotations__, choose.__annotations__, Record.__annotations__, a.item)
print(Record.read.__annotations__ is a.read.__annotations__ is b.read.__annotations__)
print(Derived.__annotations__, Derived.read.__annotations__)
