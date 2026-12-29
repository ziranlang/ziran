# Covers: stdlib.types.CoroutineType
# Calls: stdlib.types.CoroutineType.send stdlib.types.CoroutineType.throw stdlib.types.CoroutineType.close
import asyncio
import types


class Prompt:
    def __await__(self):
        try:
            reply = yield 'ready'
            return reply * 2
        except KeyError as error:
            print('retry', str(error))
            return (yield 'again')
        finally:
            print('prompt done')


async def child():
    try:
        return 1 + await Prompt()
    finally:
        print('child done')


async def parent(work):
    try:
        return 3 * await work
    except asyncio.CancelledError as error:
        print('cancel', str(error))
        raise
    finally:
        print('parent done')


def state():
    print(outer.cr_suspended, outer.cr_await is inner,
          outer.cr_frame is None, inner.cr_frame is None)


for action in ('send', 'retry', 'cancel', 'raise', 'close'):
    inner = child()
    outer = parent(inner)
    print(action, isinstance(outer, types.CoroutineType), outer.send(None))
    state()
    try:
        if action == 'retry':
            print(outer.throw(KeyError('missing')))
            state()
        if action == 'cancel':
            outer.throw(asyncio.CancelledError('quit'))
        elif action == 'raise':
            outer.throw(ValueError('bad'))
        elif action == 'close':
            print(outer.close())
        else:
            outer.send(7)
    except StopIteration as end:
        print('result', end.value)
    except BaseException as error:
        print(type(error).__name__, str(error))
    state()
    print(outer.close())


async def expressions():
    values = [await Prompt() for i in range(2)]
    return {'numbers': values, 'check': 0 < await Prompt() < 10 and await Prompt()}


work = expressions()
print(work.send(None))
for reply in (1, 2, 3, 4):
    try:
        print(work.send(reply))
    except StopIteration as end:
        print(end.value)
