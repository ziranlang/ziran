# Covers: Call
trace = []


def emit(label):
    trace.append(label)
    return label


def invoke(**kw):
    trace.append('invoke')
    return list(kw.items())


def forward(first, *args, **kw):
    print(first, args, list(kw.items()))


for action in (
    lambda: invoke(**{'x': 0}, x=emit('repeat'), y=emit('group'), **{'z': emit('later')}),
    lambda: invoke(x=emit('first'), **{'x': emit('again')}, z=emit('later')),
    lambda: invoke(**{'left': None}, **{'left': None}),
    lambda: invoke(**{'constructor': 1, 'x-y': 3, 'é': 'yes'}),
    lambda: invoke(**{0: 'a'}, y=emit('extra')),
    lambda: invoke(**None),
):
    trace.clear()
    try:
        print(action(), trace)
    except TypeError as error:
        print(type(error).__name__, 'multiple values' in str(error), trace)
forward(1, *[2, 3], alpha=4, **{'beta': 5}, gamma=6)
