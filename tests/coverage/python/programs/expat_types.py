# Covers: stdlib.pyexpat.XMLParserType stdlib.xml.parsers.expat.XMLParserType stdlib.pyexpat.native_encoding stdlib.xml.parsers.expat.native_encoding
import pyexpat
import xml.parsers.expat as expat

print(pyexpat.XMLParserType is expat.XMLParserType)
for lib in (pyexpat, expat):
    parser = lib.ParserCreate()
    print(type(parser) is lib.XMLParserType, isinstance(parser, lib.XMLParserType))
    print(type(parser).__module__, type(parser).__name__)
    try:
        lib.XMLParserType()
    except TypeError as error:
        print(str(error))
    text = '<node>ñπ🐍</node>'
    values = []
    parser.CharacterDataHandler = values.append
    print(lib.native_encoding, parser.Parse(text.encode(lib.native_encoding), True), values)
print(pyexpat.native_encoding == expat.native_encoding)
