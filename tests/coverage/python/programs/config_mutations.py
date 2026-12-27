# Covers: stdlib.configparser.ConfigParser stdlib.configparser.RawConfigParser
# Calls: stdlib.configparser.ConfigParser.update stdlib.configparser.ConfigParser.setdefault stdlib.configparser.ConfigParser.pop stdlib.configparser.ConfigParser.popitem stdlib.configparser.RawConfigParser.update stdlib.configparser.RawConfigParser.setdefault stdlib.configparser.RawConfigParser.pop stdlib.configparser.RawConfigParser.popitem stdlib.configparser.SectionProxy.setdefault stdlib.configparser.SectionProxy.pop stdlib.configparser.SectionProxy.popitem
import configparser

for parser in (configparser.ConfigParser(), configparser.RawConfigParser()):
    print(parser.update({'one': {'key': 'a', 'keep': 'old'}}, two={'v': '2'}))
    print(parser.update([('one', {'Key': 'b'})]), parser.sections())
    existing = parser.setdefault('one', {'replaced': 'no'})
    print(existing is parser['one'], list(existing.items()))
    defaults = {'flag': 'yes'}
    print(parser.setdefault('three', defaults) is defaults, parser['three'].getboolean('flag'))
    print(existing.setdefault('KEY', 'x'), existing.setdefault('Title', 'demo'))
    print(existing.pop('unknown', 'absent'), existing.pop('key'), existing.popitem())
    try:
        existing.popitem()
    except KeyError as error:
        print('empty section', error.args)
    print(parser.pop('none', 0), parser.pop('two').name)
    name, section = parser.popitem()
    print(name, section is existing, parser.sections())
    try:
        parser.pop('DEFAULT', 'unused')
    except ValueError as error:
        print(str(error))
    parser.pop('three')
    try:
        parser.popitem()
    except KeyError as error:
        print('empty parser', error.args)
