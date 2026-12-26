# Covers: stdlib.configparser
# Calls: stdlib.configparser.ConfigParser.read
from configparser import ConfigParser

parser = ConfigParser()
with open('first.ini', 'w') as stream:
    stream.write('[app]\nname = alpha\nlimit = 10\n')
with open('second.ini', 'w') as stream:
    stream.write('[app]\nname = 雪\n')
print(parser.read(['first.ini', 'missing.ini', 'second.ini'], encoding='utf-8'))
print(parser['app']['name'], parser.getint('app', 'limit'))
