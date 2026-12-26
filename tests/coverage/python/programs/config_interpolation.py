# Covers: stdlib.configparser
# Calls: stdlib.configparser.BasicInterpolation stdlib.configparser.ExtendedInterpolation stdlib.configparser.RawConfigParser.get stdlib.configparser.RawConfigParser.read_string
import configparser as cp

p = cp.ConfigParser(interpolation=cp.ExtendedInterpolation())
p.read_string('''[DEFAULT]
root = /srv
[Paths]
base = ${root}/app
name = tool
[Other]
command = ${Paths:base}/bin/${Paths:NAME} $$HOME
log = ${Paths:base}/log
''')
print(p.items('Other'), p.get('Other', 'command', raw=True))
p['Paths']['name'] = 'new'
p['DEFAULT']['root'] = '/data'
print(p['Other']['command'])
for parser in [cp.RawConfigParser(), cp.ConfigParser(interpolation=None), cp.ConfigParser(interpolation=cp.BasicInterpolation())]:
    parser.read_string('[a]\nkey=foo\ncopy=%(KEY)s %%\n')
    print(parser.get('a', 'copy'), parser.items('a', raw=True))
