# Covers: stdlib.pprint
from pprint import pformat

for text in ['the quick brown fox jumps over the lazy dog', 'one\ntwo\nthree', 'a  b  c  d', '本日は 晴天 なり', 'a longwordunbrokentext', 'one two three four ']:
    print(repr(pformat(text, width=10)))
    print(repr(pformat({'s': text}, width=15)))
print(repr(pformat(b'abcdefgh0123456789', width=13)))
