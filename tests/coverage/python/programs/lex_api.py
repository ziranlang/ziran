# Covers: stdlib.tokenize stdlib.token stdlib.tabnanny
import token, tokenize as lex, tabnanny
from tokenize import *
from io import StringIO

print(lex.__all__ == token.__all__ + ['tokenize', 'generate_tokens', 'detect_encoding', 'untokenize', 'TokenInfo', 'open', 'TokenError'])
print(tabnanny.__all__, tabnanny.__version__)
print(N_TOKENS, tok_name is token.tok_name, EXACT_TOKEN_TYPES is token.EXACT_TOKEN_TYPES)
print(TokenInfo._fields, TokenInfo._make((NAME, 'n', (1, 0), (1, 1), 'n')))
source = StringIO('count = 2\nvalue = count\n')
parts = generate_tokens(source.readline)
print(source.tell(), next(parts).string, source.tell(), next(parts).exact_type, source.tell())
print([t.string for t in parts], source.tell())

t = TokenInfo(type=OP, string='==', start=(1, 0), end=(1, 2), line='==')
print(t, t._asdict(), t._fields)
print(t._replace(string='!=').exact_type, t.exact_type, t.__getnewargs__())
try:
    t._replace(missing=1)
except TypeError:
    print('unknown field')
try:
    TokenInfo._make((1, 2))
except TypeError as e:
    print(e)
