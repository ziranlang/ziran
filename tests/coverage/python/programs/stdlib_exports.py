# Covers: stdlib.colorsys stdlib.fnmatch stdlib.keyword stdlib.textwrap
import colorsys as colors
import fnmatch as matching
import keyword as words
import textwrap as wrapping
from colorsys import *
from fnmatch import *
from keyword import *
from textwrap import *

print(colors.__name__, colors.__all__)
print(matching.__name__, matching.__all__)
print(words.__name__, words.__all__)
print(wrapping.__name__, wrapping.__all__)
print(rgb_to_hsv is colors.rgb_to_hsv, iskeyword is words.iskeyword)
print(format(colors.ONE_THIRD, '.8f'), format(colors.ONE_SIXTH, '.8f'),
      format(colors.TWO_THIRD, '.8f'))
print(filter(['a.py', 'b', 'c.py'], '*.py'), fnmatch('abc', 'a?c'))
print(iskeyword('def'), issoftkeyword('match'), 'as' in kwlist)
print(wrap('one two three', 7), fill('hello world', 12))

def dependencies():
    import colorsys as inner
    from textwrap import wrap as split
    return inner is colors, split is wrapping.wrap

print(dependencies())
