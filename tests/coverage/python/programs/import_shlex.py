# Covers: stdlib.shlex
# Calls: stdlib.shlex.join stdlib.shlex.quote stdlib.shlex.split
import shlex
from shlex import join, quote

for words in [[], [''], ['a b', "can't", 'café', '😀', '', 'a\nb', 'A%+=@:,./-_9']]:
    command = join(words)
    print(command, shlex.split(command) == words)
print(quote('a\x00b'), quote(s='safe'), join(split_command=('alpha', 'a b')))
for line in ['one "two three" \'\'x', 'q# comment\nnext', '"abc"tail',
             'a\\ b "x\\q"', 'a\\', "x 'z", '"a\\', 'a\u00a0b', 'a\x00b']:
    for posix in [False, True]:
        for comments in [False, True]:
            try:
                print(shlex.split(line, comments=comments, posix=posix))
            except ValueError as error:
                print(str(error))
try:
    shlex.split(None)
except ValueError as error:
    print(str(error))
