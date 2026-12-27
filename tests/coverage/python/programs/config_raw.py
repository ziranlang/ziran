# Covers: stdlib.configparser.Interpolation
# Calls: stdlib.configparser.RawConfigParser.add_section stdlib.configparser.RawConfigParser.defaults stdlib.configparser.RawConfigParser.getboolean stdlib.configparser.RawConfigParser.getfloat stdlib.configparser.RawConfigParser.getint stdlib.configparser.RawConfigParser.has_option stdlib.configparser.RawConfigParser.has_section stdlib.configparser.RawConfigParser.options stdlib.configparser.RawConfigParser.optionxform stdlib.configparser.RawConfigParser.read stdlib.configparser.RawConfigParser.read_dict stdlib.configparser.RawConfigParser.remove_option stdlib.configparser.RawConfigParser.remove_section stdlib.configparser.RawConfigParser.set stdlib.configparser.RawConfigParser.write
import configparser as c
import io

raw = c.RawConfigParser(defaults={'level': '0'}, interpolation=c.Interpolation())
print(raw.add_section('app'), raw.defaults(), raw.has_section('app'))
print(raw.set('app', 'Mixed', '42'), raw.optionxform('Mixed'), raw.getint('app', 'mixed'))
raw.read_dict({'app': {'ratio': '1.25', 'flag': 'on', 'path': '%(root)s/a'}})
print(raw.options('app'), raw.has_option('app', 'level'))
print(raw.getfloat('app', 'ratio'), raw.getboolean('app', 'flag'), raw.get('app', 'path'))
print(raw.read(['unavailable.ini']))
stream = io.StringIO()
raw.write(stream)
print(stream.getvalue())
print(raw.remove_option('app', 'Mixed'), raw.remove_section('app'), raw.has_section('app'))
