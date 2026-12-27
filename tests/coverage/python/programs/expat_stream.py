# Covers: stdlib.xml.parsers.expat
# Calls: stdlib.xml.parsers.expat.XMLParserType.Parse stdlib.xml.parsers.expat.XMLParserType.ParseFile
from xml.parsers import expat
from io import BytesIO

events = []
parser = expat.ParserCreate()
parser.CharacterDataHandler = lambda chunk: events.append(chunk)
print(parser.Parse('<!-- start --><doc>', False))
print(parser.ParseFile(BytesIO(b'first&amp;next</doc>')))
print(events)
