# Covers: stdlib.difflib
# Calls: stdlib.difflib.SequenceMatcher.find_longest_match stdlib.difflib.SequenceMatcher.get_grouped_opcodes stdlib.difflib.SequenceMatcher.get_matching_blocks stdlib.difflib.SequenceMatcher.get_opcodes stdlib.difflib.SequenceMatcher.quick_ratio stdlib.difflib.SequenceMatcher.ratio stdlib.difflib.SequenceMatcher.real_quick_ratio stdlib.difflib.SequenceMatcher.set_seq1 stdlib.difflib.SequenceMatcher.set_seq2 stdlib.difflib.SequenceMatcher.set_seqs
from difflib import SequenceMatcher, get_close_matches

print(get_close_matches('appel', ['ape', 'apple', 'apply', 'appel', 'maple']))
print(get_close_matches('abc', ['cba', 'ab', 'ac', 'bc', 'b', 'abc'], cutoff=0.5, n=5))
print(get_close_matches('猫', ['🐈', '猫猫', '狗', '猫'], 3))
for limit, cutoff in [(0, 0.3), (2, -1), (2, 1.1)]:
    try:
        get_close_matches('abc', ['abc'], limit, cutoff)
    except ValueError as e:
        print(str(e))
matcher = SequenceMatcher(None, ' abcd', 'abcd abcd')
match = matcher.find_longest_match()
print(match.a, match.b, match.size, tuple(match))
print([tuple(block) for block in matcher.get_matching_blocks()])
matcher.set_seqs('qabxcd', 'abycdf')
print(matcher.get_opcodes())
print(matcher.ratio(), matcher.quick_ratio(), matcher.real_quick_ratio() == 1.0)
matcher.set_seq1('abycdf')
print(matcher.ratio() == 1.0, matcher.get_opcodes())
matcher.set_seq2('')
print(matcher.get_opcodes())
for a, b in [('tide', 'diet'), ('diet', 'tide'), ('🍋a🍋', 'b🍋'), ('aaab', 'ababa')]:
    m = SequenceMatcher(a=a, b=b)
    print(m.ratio(), [tuple(t) for t in m.get_matching_blocks()])
print(SequenceMatcher(lambda c: c == ' ', ' abcd', 'abcd abcd').get_opcodes())
print(SequenceMatcher(None, [1, 2, 3], [0, 1, 2, 4]).get_opcodes())
for auto in [True, False]:
    m = SequenceMatcher(None, 'b' + 'x' * 205, 'a' + 'x' * 205, autojunk=auto)
    print(tuple(m.find_longest_match()))
print(SequenceMatcher().ratio() == 1.0)
for a, b in [('123x45678y90', '123a45678b90'), ('abc', 'abc'), ('a', ''), ('', '')]:
    m = SequenceMatcher(None, a, b)
    groups = m.get_grouped_opcodes(n=1)
    print(m.get_opcodes())
    print(list(groups), m.get_opcodes())
    print(list(m.get_grouped_opcodes()))
    print(list(m.get_grouped_opcodes(0)))
    print(tuple(m.find_longest_match(alo=0, bhi=len(b) // 2)))
