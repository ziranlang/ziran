# Covers: stdlib.shlex.shlex
# Calls: stdlib.shlex.shlex.error_leader stdlib.shlex.shlex.get_token stdlib.shlex.shlex.push_token stdlib.shlex.shlex.read_token
import io
import shlex

for posix in (False, True):
    src = io.StringIO('abc,def\n# skip\n"a b" tail\\ end')
    lexer = shlex.shlex(src, infile='commands', posix=posix)
    print(lexer.error_leader(), lexer.read_token(), src.tell())
    print(lexer.push_token('first'), lexer.push_token('second'))
    print(lexer.get_token(), lexer.get_token(), lexer.get_token(), lexer.get_token())
    print(lexer.lineno, lexer.error_leader('nested', 7), list(lexer), lexer.get_token())
    print(src.tell(), lexer.error_leader())
    lexer = shlex.shlex('one::two#x\n3,4\n\'\' end', posix=posix, punctuation_chars=':')
    lexer.whitespace += ','
    lexer.commenters = ''
    print(list(lexer), lexer.lineno, lexer.error_leader())
for line in ('"bad', 'end\\', '"abc\\q\\""', 'a\\ b', 'foo💡bar', "''\"\" -o=value"):
    lexer = shlex.shlex(line, posix=True)
    try:
        print(list(lexer))
    except ValueError as error:
        print(str(error), lexer.state, lexer.token)
