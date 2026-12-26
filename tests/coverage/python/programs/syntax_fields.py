# Covers: builtin.SyntaxError builtin.IndentationError builtin.TabError
# Reads: builtin.IndentationError.end_lineno builtin.IndentationError.end_offset builtin.IndentationError.filename builtin.IndentationError.lineno builtin.IndentationError.msg builtin.IndentationError.offset builtin.IndentationError.print_file_and_line builtin.IndentationError.text builtin.SyntaxError.end_lineno builtin.SyntaxError.end_offset builtin.SyntaxError.filename builtin.SyntaxError.lineno builtin.SyntaxError.msg builtin.SyntaxError.offset builtin.SyntaxError.print_file_and_line builtin.SyntaxError.text builtin.TabError.end_lineno builtin.TabError.end_offset builtin.TabError.filename builtin.TabError.lineno builtin.TabError.msg builtin.TabError.offset builtin.TabError.print_file_and_line builtin.TabError.text
for cls in (SyntaxError, IndentationError, TabError):
    for error in (cls(), cls('incomplete'), cls('invalid', ('src.py', 4, 6, 'print!')),
                  cls('unexpected', ('block.py', 7, 2, ' x', 8, 3))):
        print(type(error).__name__, error.msg, error.filename, error.text)
        print(error.lineno, error.offset, error.end_lineno, error.end_offset, error.print_file_and_line)
        print(str(error), error.args)
    for size in (3, 5, 7):
        try:
            cls('invalid', (None,) * size)
        except (TypeError, ValueError) as error:
            print(type(error).__name__, str(error))
for info in (('dir/src.py', None, None, None), (None, 8, 1, 'x'), (None, None, None, None)):
    print(str(SyntaxError('invalid', info)))
