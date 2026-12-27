# Covers: stdlib.tokenize.TokenInfo
# Calls: stdlib.tokenize.TokenInfo.count stdlib.tokenize.TokenInfo.index
from tokenize import TokenInfo, NAME

part = TokenInfo(NAME, 'key', (1, 0), (1, 3), 'key')
print(part.count('key'), part.count((1, 3)), part.index('key', 2))
try:
    part.index('other')
except ValueError as error:
    print(str(error))
