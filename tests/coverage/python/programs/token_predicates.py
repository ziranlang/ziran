# Covers: stdlib.token
import token
from token import *

print(token.__all__)
for n in [-3, 0, ENCODING, N_TOKENS, 255, NT_OFFSET, 257, 999, False, True, 0.5]:
    print(n, ISTERMINAL(x=n), ISNONTERMINAL(n), ISEOF(n))
print(ENDMARKER, EXACT_TOKEN_TYPES[':='], tok_name[DOUBLESLASHEQUAL])
print(ISEOF(''), ISEOF(None))
try:
    ISTERMINAL('x')
except TypeError as exc:
    print(str(exc))
try:
    ISNONTERMINAL(None)
except TypeError as exc:
    print(str(exc))
