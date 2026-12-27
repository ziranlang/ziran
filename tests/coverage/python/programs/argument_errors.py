# Covers: stdlib.argparse
# Calls: stdlib.argparse.Action stdlib.argparse.Action.format_usage stdlib.argparse.ArgumentError stdlib.argparse.ArgumentError.add_note stdlib.argparse.ArgumentError.with_traceback stdlib.argparse.ArgumentParser.error stdlib.argparse.ArgumentParser.exit stdlib.argparse.ArgumentTypeError stdlib.argparse.ArgumentTypeError.add_note stdlib.argparse.ArgumentTypeError.with_traceback stdlib.argparse.BooleanOptionalAction stdlib.argparse.BooleanOptionalAction.format_usage
import argparse as ap

action = ap.Action(['-n', '--number'], 'number')
flag = ap.BooleanOptionalAction(['-q', '--quiet'], 'quiet')
print(action.dest, action.format_usage(), flag.format_usage())
for problem in (ap.ArgumentError(action, 'not numeric'), ap.ArgumentTypeError('invalid port')):
    problem.add_note('check parameter')
    print(str(problem), problem.__notes__, problem.with_traceback(None) is problem)
parser = ap.ArgumentParser(prog='run')
try:
    parser.exit(7)
except SystemExit as error:
    print(error.code)
try:
    parser.error('invalid option')
except SystemExit as error:
    print(error.code)
