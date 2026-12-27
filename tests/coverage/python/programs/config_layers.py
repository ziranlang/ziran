# Covers: stdlib.configparser stdlib.configparser.DuplicateOptionError
# Calls: stdlib.configparser.ConfigParser.read_file stdlib.configparser.ConfigParser.optionxform
from configparser import ConfigParser, DuplicateOptionError

p = ConfigParser()
p.read_file(['[shared]\n', 'key = first\n', 'a=5\n'])
p.read_string('[shared]\nkey = second\n[other]\nanswer=4\n')
p.read_dict({'shared': {'key': 'last', 'b': 2}})
print(p.sections(), p.items('shared'), list(p['shared'].values()))
for option in ('KEY', 'Key', 'key'):
    name = p.optionxform(option)
    print(name, p['shared'][name])
print(p.optionxform('  Some KEY  '), p.optionxform('Café'))
print(p.get(section='shared', option='Key'), p.has_option(section='shared', option='a'))
print(p.remove_option(section='shared', option='a'), p.has_section(section='other'))
p.add_section(section='new')
p.set(section='new', option='x', value='yes')
print(p.options(section='new'), p.remove_section(section='other'))
try:
    p.read_dict({'sect': {'KEY': 'first', 'key': 'second'}})
except DuplicateOptionError as e:
    print(e.source, e.lineno, e.section, e.option)
print(p['sect']['key'])
