# Covers: stdlib.configparser.ConfigParser
# Calls: stdlib.configparser.ConverterMapping.setdefault stdlib.configparser.ConverterMapping.pop stdlib.configparser.ConverterMapping.popitem stdlib.configparser.ConverterMapping.clear
import configparser

parser = configparser.ConfigParser()
parser.read_string('[user]\nname = alice\n')
view = parser['user']
converters = parser.converters


def title(value):
    return value.title()


print(converters.setdefault('title', title) is title, view.gettitle('name'))
print(converters.setdefault('title', str) is title, parser.gettitle('user', 'name'))
print(converters.pop('title') is title, hasattr(view, 'gettitle'))
print(converters.pop('missing', 'absent'))
print(converters.popitem(), sorted(converters))
print(converters.clear(), list(converters), list(parser.keys()))
try:
    converters.popitem()
except KeyError as error:
    print(error.args)
