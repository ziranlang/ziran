# Covers: stdlib.configparser.ConfigParser.BOOLEAN_STATES stdlib.configparser.RawConfigParser.BOOLEAN_STATES
import configparser

print(configparser.ConfigParser.BOOLEAN_STATES is configparser.RawConfigParser.BOOLEAN_STATES)
for parser in (configparser.ConfigParser(), configparser.RawConfigParser()):
    parser.add_section('flags')
    for word, value in sorted(parser.BOOLEAN_STATES.items()):
        parser.set('flags', 'active', word.upper())
        print(word, value, parser.getboolean('flags', 'active'))
    parser.BOOLEAN_STATES = {'enabled': True, 'disabled': False}
    for word in ('enabled', 'DISABLED', 'yes'):
        parser.set('flags', 'active', word)
        try:
            print(parser.getboolean('flags', 'active'))
        except ValueError as error:
            print(str(error))
