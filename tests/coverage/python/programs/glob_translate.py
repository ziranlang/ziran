# Covers: stdlib.glob
# Calls: stdlib.glob.translate
import glob

for p in ['*', '**', 'a/*/b.txt', '**/*.py', 'dir/**/x?', 'a/**/**/b', '.*/[a-z]*.md', '*a*b*', 'a//b', 'a[.].?']:
    print(p, glob.translate(p), glob.translate(p, recursive=True), glob.translate(p, recursive=True, include_hidden=True))
print(glob.translate('**/*.txt', recursive=True, seps='/\\'))
for p in ['a[b]?.txt', 'dir/**/f', 'a[!a-z]#', b'abc[*]?.py']:
    print(glob.escape(p), glob.has_magic(p))
