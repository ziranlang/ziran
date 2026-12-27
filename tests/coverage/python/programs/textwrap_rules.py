# Covers: stdlib.textwrap.TextWrapper.unicode_whitespace_trans stdlib.textwrap.TextWrapper.sentence_end_re stdlib.textwrap.TextWrapper.wordsep_simple_re
import re
from textwrap import TextWrapper, wrap

wrapper = TextWrapper(width=12, break_on_hyphens=False, fix_sentence_endings=True)
spaces = TextWrapper.unicode_whitespace_trans
separator = TextWrapper.wordsep_simple_re
sentence = TextWrapper.sentence_end_re
print(spaces is wrapper.unicode_whitespace_trans, sorted(spaces.items()))
print(separator is wrapper.wordsep_simple_re, separator.groups, repr(separator.pattern))
print(sentence is wrapper.sentence_end_re, sentence.groups, repr(sentence.pattern))
for line in ('', 'a-b  c--d', 'left\t\nright\f\v', '\rA\u00a0B\u3000C ', 'yes. Go.', 'α\n🦊'):
    print(repr(line.translate(spaces)), separator.split(line), wrapper.wrap(line))
for word in ('Hi.', 'x?', 'ab!"', "hi.'", 'X.', 'π!', 'ok.\n', 'end...', 'a!?'):
    match = sentence.search(word)
    print(word, match.group() if match else None, wrapper.wrap(word + ' Next'))

wrapper.unicode_whitespace_trans = {ord('!'): '?', ord('x'): None, ord('_'): ' '}
wrapper.sentence_end_re = re.compile(r'[:?]\Z')
wrapper.wordsep_simple_re = re.compile(r'([, ]+)')
print(wrapper.wrap('xA!_B: C!'))
wrapper.width = 5
print(wrapper.wrap('one,two,three'))
print(wrap('one,two,three', width=5, break_on_hyphens=False))
print(TextWrapper().wrap('xA!_B: C!'))
print(type(wrapper) is TextWrapper, TextWrapper.__module__, TextWrapper.__name__)
existing = TextWrapper(width=6, break_on_hyphens=False)
TextWrapper.wordsep_simple_re = re.compile(r'([/]+)')
print(existing.wrap('one/two/three'))
print(wrap('one/two/three', width=6, break_on_hyphens=False))
print(wrapper.wrap('one,two,three'))
try:
    TextWrapper(8, '', '', True, True, False, True, True, True, 8, 1)
except TypeError:
    print('max_lines is keyword-only')
