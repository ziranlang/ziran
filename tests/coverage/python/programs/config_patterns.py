# Covers: stdlib.configparser.RawConfigParser.SECTCRE stdlib.configparser.RawConfigParser.OPTCRE stdlib.configparser.RawConfigParser.OPTCRE_NV stdlib.configparser.RawConfigParser.NONSPACECRE stdlib.configparser.ConfigParser.SECTCRE stdlib.configparser.ConfigParser.OPTCRE stdlib.configparser.ConfigParser.OPTCRE_NV stdlib.configparser.ConfigParser.NONSPACECRE stdlib.configparser.ConverterMapping.GETTERCRE
from configparser import ConfigParser, RawConfigParser, ConverterMapping
import re


def check(pattern, samples):
    print(pattern.groups, bool(pattern.flags & re.VERBOSE))
    for sample in samples:
        m = pattern.match(sample)
        print(repr(sample), None if m is None else (m.span(), m.groupdict(), m.groups()))


sections = ['[site]', '[a] trailing', '[]', '[a[b]c]', ' [heading]', '[unterminated']
options = ['name : text', 'k=1:2', 'key only', '  a b  =  ', ':value', '', 'π\t:\t蓝', 'x = one\n']
for pattern in (RawConfigParser.SECTCRE, ConfigParser.SECTCRE):
    check(pattern, sections)
for pattern in (RawConfigParser.OPTCRE, ConfigParser.OPTCRE, RawConfigParser.OPTCRE_NV, ConfigParser.OPTCRE_NV):
    check(pattern, options)
for pattern in (RawConfigParser.NONSPACECRE, ConfigParser.NONSPACECRE):
    for line in ['   ', '\t  item', 'π', '\n#comment']:
        match = pattern.search(line)
        print(None if match is None else (match.start(), match.group()))
check(ConverterMapping.GETTERCRE, ['get', 'getint', 'geté', 'forget', 'Get', 'get_size'])
parser = ConfigParser(allow_no_value=True)
parser.SECTCRE = re.compile(r'<(?P<header>[^>]+)>')
parser.read_string('<first>\nKey=OK\nflag\n<next>\nx: 3\n')
print(parser.sections(), parser.items('first'), parser.getint('next', 'x'))
