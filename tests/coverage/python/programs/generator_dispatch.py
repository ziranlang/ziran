# Covers: Yield YieldFrom Try
# Calls: stdlib.types.GeneratorType.send stdlib.types.GeneratorType.throw stdlib.types.GeneratorType.close


def relay(label):
    try:
        try:
            value = yield label
        except KeyError as error:
            value = yield error
        else:
            print('normal', label, value)
        return value
    finally:
        print('child cleanup', label)


def parent(label):
    try:
        result = yield from relay(label)
        yield result
    finally:
        print('parent cleanup', label)


left = parent('left')
right = parent('right')
print(next(left), next(right))
marker = KeyError('resume')
print(left.throw(marker) is marker)
print(right.send(12), left.send(31))
print(next(left, 'done'), right.close())


# A second input can replace a pending exception while a finalizer is suspended.
def recover():
    try:
        yield 'ready'
    finally:
        value = yield 'cleaning'
        print('resumed cleanup', value)


for replace in (False, True):
    gen = recover()
    print(next(gen), gen.throw(marker))
    try:
        if replace:
            gen.throw(ValueError('replacement'))
        else:
            gen.send(5)
    except (KeyError, ValueError) as error:
        print(type(error).__name__, error is marker)
    print(next(gen, 'closed'), gen.close())


# Reentry must fail even when no frame or state attributes are inspected.
def reenter():
    try:
        next(active)
    except ValueError as error:
        print('busy', str(error))


def guarded():
    try:
        reenter()
        yield 'first'
    except KeyError:
        reenter()
        yield 'second'
    finally:
        reenter()
        print('guarded cleanup')


active = guarded()
print(next(active), active.throw(KeyError('retry')))
print(active.close(), next(active, 'done'))
