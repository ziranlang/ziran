# Covers: stdlib.configparser.ConfigParser stdlib.configparser.RawConfigParser
# Calls: stdlib.configparser.ConfigParser.clear stdlib.configparser.ConfigParser.keys stdlib.configparser.ConfigParser.values stdlib.configparser.ConverterMapping.get stdlib.configparser.ConverterMapping.items stdlib.configparser.ConverterMapping.keys stdlib.configparser.ConverterMapping.update stdlib.configparser.ConverterMapping.values stdlib.configparser.RawConfigParser.clear stdlib.configparser.RawConfigParser.keys stdlib.configparser.RawConfigParser.values stdlib.configparser.SectionProxy.clear stdlib.configparser.SectionProxy.get stdlib.configparser.SectionProxy.update stdlib.configparser.SectionProxy.values
import configparser as c

for parser in (c.RawConfigParser(), c.ConfigParser()):
    parser.read_dict({'Main': {'Color': 'red', 'Count': '12'}, 'Second': {'x': 'y'}})
    print(list(parser.keys()), list(parser.values()))
    section = parser['Main']
    print(section.get('missing'), section.get('COLOR'), section.get('count', 'no'))
    print(section.update({'Color': 'blue', 'Name': 'sample'}), list(section.values()))
    converters = parser.converters
    print(list(converters.keys()), list(converters.values()), list(converters.items()))
    print(converters.get('int') is None, converters.get('unknown', 9))
    print(converters.update({'double': lambda n: 2 * int(n)}), section.getdouble('count'))
    print(section.clear(), list(section), list(parser.keys()))
    print(parser.clear(), list(parser.keys()), list(parser.values()))
