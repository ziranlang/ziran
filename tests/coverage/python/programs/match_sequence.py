# Covers: stdlib.difflib.Match
# Calls: stdlib.difflib.Match.count stdlib.difflib.Match.index
from difflib import Match

block = Match(2, 3, 2)
print(block.count(2), block.count(1), block.index(2), block.index(2, -2))
try:
    block.index(5)
except ValueError as error:
    print(str(error))
