# Covers: stdlib.tokenize.TokenInfo
# Reads: stdlib.tokenize.TokenInfo.end stdlib.tokenize.TokenInfo.exact_type stdlib.tokenize.TokenInfo.line stdlib.tokenize.TokenInfo.start stdlib.tokenize.TokenInfo.string stdlib.tokenize.TokenInfo.type
import token
from tokenize import TokenInfo

for kind, text in [(token.OP, '+='), (token.OP, '...'), (token.NAME, 'value'), (token.OP, '??')]:
    part = TokenInfo(kind, text, (2, 3), (2, 3 + len(text)), '   ' + text + '\n')
    print(part.type, part.exact_type, part.string, part.start, part.end, repr(part.line))
