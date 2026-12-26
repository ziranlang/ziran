# Covers: stdlib.difflib stdlib.difflib.Differ stdlib.difflib.HtmlDiff stdlib.difflib.IS_CHARACTER_JUNK stdlib.difflib.IS_LINE_JUNK stdlib.difflib.SequenceMatcher stdlib.difflib.context_diff stdlib.difflib.get_close_matches stdlib.difflib.ndiff stdlib.difflib.restore stdlib.difflib.unified_diff
import difflib
a = 'one\ntwo\nthree\nfour\n'.splitlines(True); b = 'ore\ntree\nfour\nemu\n'.splitlines(True)
print(''.join(difflib.ndiff(a, b)), end=''); print(''.join(difflib.unified_diff(a, b, 'x', 'y', n=1)), end=''); print(''.join(difflib.context_diff(a, b, 'x', 'y')), end='')
d = list(difflib.ndiff(a, b)); print(''.join(difflib.restore(d, 1)), end='')
s = difflib.SequenceMatcher(None, 'abxcd', 'abcd'); print(s.get_matching_blocks(), s.ratio(), s.get_opcodes(), s.find_longest_match(0, 5, 0, 4))
print(difflib.get_close_matches('appel', ['ape', 'apple', 'peach']), difflib.IS_LINE_JUNK('#\n'), difflib.IS_CHARACTER_JUNK(' '))
print(len(difflib.HtmlDiff().make_table(a, b)), list(difflib.Differ().compare(['a b\n'], ['a  b\n'])))
