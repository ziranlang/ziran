# Covers: stdlib.getopt stdlib.getopt.error
from getopt import GetoptError, error, getopt

print(GetoptError is error, issubclass(error, Exception))
print(repr(GetoptError('bad flag')), GetoptError('bad flag').args)
for token in ['-x', '-:', '-ab', '--bad', '--d', '--debug=', '--debug=x', '--dir']:
    try:
        getopt([token], 'ab:', ['debug', 'directory='])
    except error as exc:
        print(type(exc).__name__, exc.opt, exc.msg, str(exc), exc.args)
