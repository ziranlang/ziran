# Covers: stdlib.pyexpat
# Calls: stdlib.pyexpat.XMLParserType.Parse stdlib.pyexpat.XMLParserType.ParseFile
from io import BytesIO
import pyexpat

parser = pyexpat.ParserCreate()
seen = []
parser.StartElementHandler = lambda tag, attrs: seen.append((tag, attrs))
print(parser.Parse(b'<root>', False))
stream = BytesIO(b'<item label="value"/></root>')
print(parser.ParseFile(stream), stream.closed, stream.tell())
print(seen)
