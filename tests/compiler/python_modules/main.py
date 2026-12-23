"""Imports in every form, compared with CPython."""
from __future__ import annotations
import importlib
import sys
from typing import TYPE_CHECKING

if TYPE_CHECKING:
    from nowhere import Nothing

print('main', __name__)


def late():
    import left
    from right import both, early
    return left.both(), both(), early


print('before')
print(late(), late())
import shop.items.tea
import shop.items.tea as tea, shop.prices as prices
from shop import items, total_price, KINDS as kinds
from shop.items import Tea, Price

print(shop.items.tea is tea, items.tea is tea, shop.prices is prices, kinds is Tea.kinds)
print(total_price(kinds), prices.calls, Tea(), Tea() == Price(2), Tea() == 2, Tea.__mro__)
print(isinstance(Tea(), Price), isinstance(Tea(), object), Tea.__module__, Tea.__doc__, type(Tea()))
prices.TABLE['tea'] = 5
prices.calls = 10
print(total_price(['tea']), prices.calls, Tea().amount)
prices.extra = 'new'
print(prices.extra, hasattr(prices, 'extra'), hasattr(prices, 'gone'), getattr(prices, 'gone', None))
from public import *
from listed import *

print(shown, visible(), floor(2.5), circle > 3, one, _two)
for name in ('_hidden', 'three'):
    try:
        print({'_hidden': lambda: _hidden, 'three': lambda: three}[name]())
    except NameError as error:
        print(error)
for attempt in range(2):
    try:
        import broken
    except ValueError as error:
        print('failed', error)
try:
    import circle as ring
except ImportError as error:
    print(str(error).split(' (')[0])
try:
    import missing.part
except ModuleNotFoundError as error:
    print(error, error.name)
try:
    import public.part
except ImportError as error:
    print(error)
try:
    from public import absent
except ImportError as error:
    print(str(error).split(' (')[0], error.name)
try:
    from math import absent
except ImportError as error:
    print(str(error).split(' (')[0])
import plain.part

print(plain.part.value, importlib.import_module('listed').three, importlib.import_module('.tea', 'shop.items') is tea)
print([name for name in dir(prices) if name[:2] != '__'], vars(prices)['calls'])
try:
    prices.gone
except AttributeError as error:
    print(error)
print([name for name in globals() if name in ('shop', 'plain', 'ring', 'late')])


class Local:
    import public
    from listed import one as uno


print(Local.uno, Local.public.shown, __import__('listed').one)
