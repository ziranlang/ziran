# Covers: stdlib.optparse
from io import StringIO
from optparse import OptionParser, IndentedHelpFormatter, TitledHelpFormatter, SUPPRESS_HELP


for formatter in [IndentedHelpFormatter(width=47), TitledHelpFormatter(width=52)]:
    parser = OptionParser(prog='scan', version='%prog 1.2', usage='%prog [options] file',
                          description='Run %prog on one or more input files.',
                          formatter=formatter, epilog='For more detail, request verbose output.')
    group = parser.add_option_group('Output', 'Output formatting')
    group.add_option('-o', '--output', metavar='PATH', help='write output to PATH')
    group.add_option('--quiet', action='store_true', help=SUPPRESS_HELP)
    parser.add_option('-n', '--count', type='int', default=4,
                      help='display the most recent items (default %default)')
    out = StringIO()
    parser.print_usage(out)
    parser.print_version(out)
    parser.print_help(out)
    print(out.getvalue())
parser = OptionParser(prog='scan', version='%prog 1.2')
for arg in ['--unknown', '--help', '--version']:
    try:
        parser.parse_args([arg])
    except SystemExit as error:
        print(error.code)
