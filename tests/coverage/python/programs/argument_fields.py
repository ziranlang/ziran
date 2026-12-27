# Covers: stdlib.argparse
# Reads: stdlib.argparse.ArgumentError.args stdlib.argparse.ArgumentTypeError.args
import argparse as ap

option = ap.Action(['-c', '--count'], 'count')
error = ap.ArgumentError(option, 'invalid count')
print(error.args[0] is option, error.args[1])
error = ap.ArgumentTypeError('not a file')
print(error.args)
