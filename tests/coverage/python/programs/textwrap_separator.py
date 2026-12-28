# Covers: stdlib.textwrap.TextWrapper.wordsep_re
import re
from textwrap import TextWrapper

wrapper = TextWrapper(width=7, replace_whitespace=False, expand_tabs=False)
separator = TextWrapper.wordsep_re
print(separator is wrapper.wordsep_re, separator.groups, int(separator.flags))
print(repr(separator.pattern))
for text in ('', 'a-b ab-cd abc-def-ghi', 'one--two --go', 'x---y', 'ab-a-b-cd',
             'a\tb\v\n c\r\f', 'goof-ball  -b!', 'πλ-δχ é--x', 'ok!----yes',
             '12-34 _a-b_ ²²-bb', '🦊--a\u00a0b', 'ab-çè\x00xyz', 'a--1'):
    print(separator.split(text), wrapper.wrap(text))
wrapper.wordsep_re = re.compile(r'([,;]+)')
print(wrapper.wrap('one;two,,three;four'))
wrapper.break_on_hyphens = False
print(wrapper.wrap('one;two,,three;four'))
