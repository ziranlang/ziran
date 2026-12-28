# Covers: stdlib.optparse
from optparse import OptionParser, OptionGroup, make_option, Values


parser = OptionParser(prog='pack', version='%prog 2.0')
parser.add_options([make_option('-v', '--verbose', action='count', default=0),
                    make_option('-n', '--number', type='int', default='012')])
parser.add_option('-f', '--file-name', action='append')
parser.add_option('--flag', action='store_true')
parser.add_option('--pair', nargs=2, type='float')
group = OptionGroup(parser, 'Settings')
group.add_option('--color', choices=['red', 'blue'], default='red')
parser.add_option_group(group)
for args in ([], ['-vvn0xFF', 'left', '--col=blue', '-fx', '--file-name', 'y', '--flag',
                  '--pair', '2.5', '-1.0', '--', '-v'], ['--num=0b1101', '-v', '-']):
    options, extra = parser.parse_args(args)
    print(options.verbose, options.number, options.file_name, options.flag,
          options.pair, options.color, extra, args)
print(parser.get_version(), parser.get_option_group('--color') is group)
parser.disable_interspersed_args()
values = Values({'verbose': 4})
result, args = parser.parse_args(['-v', 'stop', '-v'], values)
print(result is values, result.verbose, args)
parser.enable_interspersed_args()
parser.remove_option('-n')
print(parser.has_option('--number'), parser.get_option('-n'))
