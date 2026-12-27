# Covers: stdlib.functools.cache stdlib.functools.lru_cache
import functools

def describe(*args, **kwargs):
    print('evaluate', args, list(kwargs.items()))
    return type(args[0]).__name__ if args else len(kwargs)

for factory in (functools.cache, functools.lru_cache, functools.lru_cache(2),
                functools.lru_cache(maxsize=None, typed=True), functools.lru_cache(-3)):
    cached = factory(describe)
    print(cached.__wrapped__ is describe, cached.__name__, cached.cache_parameters())
    print([cached(value) for value in (1, 1.0, True, 1, 2, 1, 3, 2)])
    print(cached(x=1, y=2), cached(y=2, x=1), cached(x=1, y=2))
    print(cached(1, 0), cached(True, 0), cached(1.0, 0))
    print(tuple(cached.cache_info()), cached.cache_clear(), tuple(cached.cache_info()))
    try:
        print(cached([]))
    except TypeError as error:
        print(str(error))
    print(tuple(cached.cache_info()))
