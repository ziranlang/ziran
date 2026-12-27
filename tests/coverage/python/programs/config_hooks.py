# Covers: stdlib.configparser.Interpolation stdlib.configparser.BasicInterpolation stdlib.configparser.ExtendedInterpolation
# Calls: stdlib.configparser.Interpolation.before_read stdlib.configparser.Interpolation.before_write stdlib.configparser.Interpolation.before_get stdlib.configparser.Interpolation.before_set stdlib.configparser.BasicInterpolation.before_read stdlib.configparser.BasicInterpolation.before_write stdlib.configparser.BasicInterpolation.before_get stdlib.configparser.BasicInterpolation.before_set stdlib.configparser.ExtendedInterpolation.before_read stdlib.configparser.ExtendedInterpolation.before_write stdlib.configparser.ExtendedInterpolation.before_get stdlib.configparser.ExtendedInterpolation.before_set
import configparser

parser = configparser.ConfigParser(interpolation=None)
parser.read_string('[main]\nvalue = disk\n[other]\npath = home\n')
for hook in (configparser.Interpolation(), configparser.BasicInterpolation(), configparser.ExtendedInterpolation()):
    print(type(hook).__name__)
    for text in ('unchanged', '%% %(value)s', '$$ ${value}/${other:path}', 'missing %', 'bad $'):
        print(hook.before_read(parser, 'main', 'title', text), hook.before_write(parser, 'main', 'title', text))
        try:
            checked = hook.before_set(parser, 'main', 'title', text)
            print(checked, hook.before_get(parser, 'main', 'title', checked, {'value': 'memory'}))
        except ValueError as error:
            print(str(error))
