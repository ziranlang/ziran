# Covers: stdlib.shlex.shlex
# Calls: stdlib.shlex.shlex.push_source stdlib.shlex.shlex.pop_source stdlib.shlex.shlex.sourcehook
import io
import shlex

lexer = shlex.shlex('first\nlast', infile='./parent', posix=True)
print(next(lexer), lexer.lineno)
child = io.StringIO('nested more')
print(lexer.push_source(child, 'child'), lexer.infile, lexer.lineno, next(lexer))
print(lexer.pop_source(), child.closed, lexer.infile, lexer.lineno)
lexer.push_source('inner "two words"', newfile='inner')
print(list(lexer), lexer.infile, lexer.lineno)
with open('tokens.txt', 'w') as out:
    out.write('alpha "two words"\nbeta')
name, source = lexer.sourcehook('"tokens.txt"')
print(name, source.read(), source.close())
lexer = shlex.shlex('before include "tokens.txt" after', infile='./main', posix=True)
lexer.source = 'include'
print(list(lexer), lexer.infile, lexer.lineno)
