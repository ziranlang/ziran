# Covers: stdlib.xml stdlib.pyexpat stdlib.pyexpat.ExpatError stdlib.xml.parsers.expat
# Calls: stdlib.pyexpat.ErrorString stdlib.pyexpat.ParserCreate stdlib.xml.parsers.expat.ParserCreate
import pyexpat
from xml.parsers import expat

print(expat.ParserCreate is pyexpat.ParserCreate)
p = expat.ParserCreate(namespace_separator='|')
events = []
p.StartElementHandler = lambda tag, attrs: events.append(('start', tag, attrs))
p.EndElementHandler = lambda tag: events.append(('end', tag))
p.CharacterDataHandler = lambda text: events.append(('text', text))
p.CommentHandler = lambda text: events.append(('comment', text))
p.ProcessingInstructionHandler = lambda name, text: events.append(('pi', name, text))
p.StartNamespaceDeclHandler = lambda key, uri: events.append(('ns',key,uri))
p.EndNamespaceDeclHandler = lambda key: events.append(('endns',key))
for chunk in [b'<a xmlns:x="urn:e">', b'<x:test attr="a&amp;b">text', b'</x:test><!--OK--><?pi txt?></a>']:
    print(p.Parse(chunk, False))
print(p.Parse(b'',True))
print(events)
q = pyexpat.ParserCreate()
try:
    q.Parse('<a></b>',True)
except pyexpat.ExpatError as e:
    print(e.code,e.lineno,e.offset,pyexpat.ErrorString(e.code))
