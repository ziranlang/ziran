# Covers: stdlib.token
import token
from token import NAME, tok_name, EXACT_TOKEN_TYPES as exact

print(token.__name__, len(token.__all__), len(tok_name), len(exact))
print(tok_name is token.tok_name, exact is token.EXACT_TOKEN_TYPES)
for code, name in tok_name.items():
    print(code, name, getattr(token, name), token.ISTERMINAL(code), token.ISNONTERMINAL(code), token.ISEOF(code))
for op, code in exact.items():
    print(op, code, tok_name[code])
print(NAME, token.FSTRING_MIDDLE, token.EXCLAMATION, token.N_TOKENS)
