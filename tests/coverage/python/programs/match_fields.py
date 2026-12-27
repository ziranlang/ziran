# Covers: stdlib.difflib.Match
# Reads: stdlib.difflib.Match.a stdlib.difflib.Match.b stdlib.difflib.Match.size
from difflib import Match, SequenceMatcher

for block in (Match(3, 2, 1), SequenceMatcher(None, 'tree', 'three').find_longest_match()):
    print(block.a, block.b, block.size, tuple(block))
