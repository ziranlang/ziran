# Covers: stdlib.asyncio.iscoroutinefunction
import asyncio
import functools
import inspect


async def fetch(value):
    raise AssertionError('inspection invoked a coroutine')


def wrapper(value):
    return fetch(value)


def generate():
    yield 1


async def events():
    yield 2


class Service:
    async def read(self, key):
        return key

    @classmethod
    async def open(cls):
        return cls()

    @staticmethod
    async def close():
        return None

    async def __call__(self):
        return True


service = Service()
for value in (fetch, wrapper, generate, events, lambda: 1, len, None, 7,
              Service, service, Service.read, service.read, Service.open,
              service.close, service.__call__, functools.partial(fetch, 1),
              functools.partial(service.read, 'a'), functools.partial(wrapper, 3)):
    print(asyncio.iscoroutinefunction(value), inspect.iscoroutinefunction(value))

wrapper._is_coroutine = True
wrapper._is_coroutine_marker = True
print(asyncio.iscoroutinefunction(wrapper), inspect.iscoroutinefunction(wrapper))
print(inspect.markcoroutinefunction(wrapper) is wrapper)
print(asyncio.iscoroutinefunction(wrapper), inspect.iscoroutinefunction(functools.partial(wrapper, 4)))

for value in (asyncio.sleep, asyncio.gather, asyncio.wait_for, asyncio.Lock.acquire,
              asyncio.Event.wait, asyncio.Event.set):
    print(inspect.iscoroutinefunction(value), asyncio.iscoroutinefunction(value))


def legacy():
    return fetch(5)


legacy._is_coroutine = asyncio.coroutines._is_coroutine
print(asyncio.iscoroutinefunction(legacy), inspect.iscoroutinefunction(legacy))
print(asyncio.iscoroutinefunction(functools.partial(legacy)))
for value in (None, 1, len, [].append):
    try:
        inspect.markcoroutinefunction(value)
    except AttributeError as error:
        print(str(error))
