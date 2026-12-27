# Covers: stdlib.configparser.RawConfigParser stdlib.configparser.ConfigParser
# Reads: stdlib.configparser.ConfigParser.converters stdlib.configparser.RawConfigParser.converters stdlib.configparser.SectionProxy.name stdlib.configparser.SectionProxy.parser
import configparser as c

for parser in (c.RawConfigParser(), c.ConfigParser()):
    parser.read_string('[First]\nkey=one\n[Second]\nkey=two\n')
    first, second = parser['First'], parser['Second']
    print(first.name, second.name, first.parser is second.parser, second.parser is parser)
    print(sorted(parser.converters), first.parser.get(second.name, 'key'))
