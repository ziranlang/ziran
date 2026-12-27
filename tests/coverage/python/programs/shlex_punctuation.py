# Covers: stdlib.shlex.shlex
# Reads: stdlib.shlex.shlex.punctuation_chars
import shlex

for punctuation in (False, True, '=/|', 'xy'):
    for posix in (True, False):
        for split in (True, False):
            lexer = shlex.shlex('x=1&&cmd /tmp/foo.py 2>>log|cat; (x+y) "&&" ~a*',
                                posix=posix, punctuation_chars=punctuation)
            lexer.whitespace_split = split
            print(lexer.punctuation_chars, list(lexer))
