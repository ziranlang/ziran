# Covers: stdlib.contextlib.AbstractContextManager stdlib.contextlib.AbstractAsyncContextManager stdlib.contextlib.ContextDecorator
import asyncio
from contextlib import (
    AbstractAsyncContextManager, AbstractContextManager, ContextDecorator,
    asynccontextmanager, contextmanager, nullcontext,
)


class Scope(AbstractContextManager):
    def __exit__(self, kind, error, trace):
        print('exit', kind is ValueError, super().__exit__(kind, error, trace))
        return kind is ValueError


class AsyncScope(AbstractAsyncContextManager):
    async def __aexit__(self, kind, error, trace):
        print('aexit', kind is KeyError, await super().__aexit__(kind, error, trace))
        return kind is KeyError


class Label(ContextDecorator):
    def __enter__(self):
        print('enter')

    def __exit__(self, kind, error, trace):
        print('leave', error)
        return kind is LookupError


class Disabled(Label):
    __exit__ = None


for base in (AbstractContextManager, AbstractAsyncContextManager):
    try:
        base()
    except TypeError as error:
        print(str(error))
    print(issubclass(Scope, base), issubclass(AsyncScope, base),
          isinstance(Label(), base), issubclass(Disabled, base),
          isinstance(nullcontext(), base))
    print(base[int].__origin__ is base)

scope = Scope()
with scope as value:
    print(value is scope)
    raise ValueError('ignore')


async def run():
    manager = AsyncScope()
    async with manager as value:
        print(value is manager)
        raise KeyError('ignore')


asyncio.run(run())


@Label()
def calculate(n, extra=0):
    if n == 0:
        raise LookupError('zero')
    if n < 0:
        raise ValueError('negative')
    return n + extra


print(calculate.__name__, calculate.__wrapped__(2), calculate(1, extra=2), calculate(0))
try:
    calculate(-1)
except ValueError as error:
    print('propagated', error)


@contextmanager
def track():
    yield 3


print(isinstance(track(), ContextDecorator), isinstance(track(), AbstractContextManager))


@asynccontextmanager
async def open_resource():
    yield 'ready'


async def check_resource():
    resource = open_resource()
    print(isinstance(resource, AbstractAsyncContextManager))
    async with resource as result:
        print(result)


asyncio.run(check_resource())


class Renew(Label):
    def _recreate_cm(self):
        print('renew')
        return Scope()


class Client:
    @Renew()
    def send(self, message):
        return message + '!'


print(Client().send('first'), Client().send('second'))
print(Label()(func=calculate.__wrapped__)(4))
