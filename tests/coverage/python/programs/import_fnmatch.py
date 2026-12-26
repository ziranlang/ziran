# Covers: stdlib.fnmatch stdlib.fnmatch.filter stdlib.fnmatch.fnmatch stdlib.fnmatch.fnmatchcase stdlib.fnmatch.translate
import fnmatch

names = ['note.txt', '.hidden', 'A.TXT', 'a/b.txt', 'café.txt', '😀.txt', '\n.txt']
patterns = ['*.txt', '?*.txt', '[a-c]*', '[!a-c]*', '[?]', '[[]', '[z-a]', '[]a]', '*a*b*']
for pattern in patterns:
    print(pattern, fnmatch.filter(names, pattern), fnmatch.translate(pattern))
for name, pattern in [('?', '[?]'), ('[', '['), ('a', '[z-a]'), ('😀', '?'),
                      ('abc', '*b*'), ('a/b', 'a?b'), (']', '[]]'),
                      (b'cafe.txt', b'*.txt')]:
    print(fnmatch.fnmatchcase(name, pattern), fnmatch.fnmatch(name, pattern))
try:
    fnmatch.fnmatch('a', b'*')
except TypeError:
    print('mixed types rejected')
for operation in [lambda: fnmatch.fnmatch('a', '*', pat='*'),
                  lambda: fnmatch.filter(['a'], '*', unknown=True),
                  lambda: fnmatch.translate('*', extra=True)]:
    try:
        operation()
    except TypeError:
        print('invalid pattern argument rejected')
