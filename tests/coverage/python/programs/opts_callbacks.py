# Covers: stdlib.optparse
import optparse


def record(option, flag, value, parser, multiplier, label):
    print(flag, option.dest, parser.largs, parser.rargs)
    setattr(parser.values, option.dest, (label, value * multiplier))


class Parser(optparse.OptionParser):
    def error(self, msg):
        raise ValueError(msg)


parser = Parser(prog='draw', conflict_handler='resolve', add_help_option=False)
parser.add_option('-r', '--radius', type='int', action='callback', callback=record,
                  callback_args=(3,), callback_kwargs={'label': 'scale'})
parser.add_option('--random', action='store_true')
parser.add_option('-x', '--mode', choices=['red', 'green'])
parser.add_option('-x', '--extra', action='append_const', dest='extras', const='one')
parser.add_option('-y', action='append_const', dest='extras', const='two')
parser.add_option('--size', type=int, nargs=2)
print(parser.get_option('--mode').get_opt_string(), parser.get_option('-x').dest)
result, args = parser.parse_args(['path', '-r2', '--mo=red', '-xyx', 'end'])
print(result.radius, result.mode, result.extras, args)
for args in [['--ra'], ['--mode', 'purple'], ['--size', '1'], ['--random=yes'],
             ['--invalid'], ['-q'], ['--size', '2', 'bad'], ['-r']]:
    try:
        parser.parse_args(args)
    except ValueError as error:
        print(str(error))
parser.set_conflict_handler('error')
try:
    parser.add_option('--mode')
except optparse.OptionConflictError as error:
    print(str(error))
for options in ({'action': 'wrong'}, {'choices': 'bad'}, {'action': 'callback'},
                {'action': 'count', 'type': 'int'}, {'const': 3}, {'unknown': 'a'}):
    try:
        optparse.Option('-z', **options)
    except optparse.OptionError as error:
        print(str(error))
