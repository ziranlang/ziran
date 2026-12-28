# Covers: stdlib.re.compile stdlib.re.finditer
import re

for pattern, value in [(r'(?=a)a', 'aba'), (r'(?!b).', 'abbc'), (r'(?<=ab)c', 'aabc'),
                       (r'(?<!x)y', 'yxy'), (r'(?<=(ab|cd))e', 'abe cde'),
                       (r'(?=(\w\w))', 'αβγ'), (r'(?=(a))b|a', 'a'),
                       (r'(?=(a+))a*b\1', 'baabac'), (r'a(?=b(?!c))', 'abc abx'),
                       (r'(?<=\w{2}-)\w+', 'hi-x αβ-γ'), (br'(?<=\x00)[^\x00]', b'\0\xff\0x')]:
    print(pattern, [(m.group(), m.groups(), m.regs, m.lastindex) for m in re.finditer(pattern, value)])
for pattern in ('(?<=a*)b', '(?<!a|bc)d'):
    try:
        re.compile(pattern)
    except re.error as e:
        print(str(e))
