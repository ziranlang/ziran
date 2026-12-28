# Covers: stdlib.xml.parsers.expat.sys
import xml.parsers.expat as expat
import sys
from xml.parsers.expat import sys as system

print(expat.sys is sys, system is expat.sys)
parser = expat.ParserCreate(expat.sys.getdefaultencoding())
words = []
parser.CharacterDataHandler = words.append
parser.Parse('<word>déjà &amp; 雪</word>'.encode(system.getdefaultencoding()), True)
print(''.join(words))
