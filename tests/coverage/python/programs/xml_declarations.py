# Covers: stdlib.xml.parsers.expat.model
# Reads: stdlib.xml.parsers.expat.XMLParserType.AttlistDeclHandler stdlib.xml.parsers.expat.XMLParserType.ElementDeclHandler stdlib.xml.parsers.expat.XMLParserType.EndDoctypeDeclHandler stdlib.xml.parsers.expat.XMLParserType.EntityDeclHandler stdlib.xml.parsers.expat.XMLParserType.NotationDeclHandler stdlib.xml.parsers.expat.XMLParserType.StartDoctypeDeclHandler stdlib.xml.parsers.expat.XMLParserType.UnparsedEntityDeclHandler
from xml.parsers import expat

model = expat.model
print(model.XML_CTYPE_EMPTY, model.XML_CTYPE_ANY, model.XML_CTYPE_MIXED,
      model.XML_CTYPE_NAME, model.XML_CTYPE_CHOICE, model.XML_CTYPE_SEQ)
print(model.XML_CQUANT_NONE, model.XML_CQUANT_OPT, model.XML_CQUANT_REP, model.XML_CQUANT_PLUS)

doc = b'''<!DOCTYPE library PUBLIC "catalog" "ref.dtd" [
<!ELEMENT library (book+, (photo | notes)?, meta*)>
<!ELEMENT book (#PCDATA|i|b)*>
<!ELEMENT photo EMPTY>
<!ELEMENT notes ANY>
<!ELEMENT meta (#PCDATA)>
<!ATTLIST book id ID #REQUIRED kind (paper | digital) "paper"
               language CDATA #IMPLIED fixed CDATA #FIXED "yes">
<!ENTITY label "Volume &#65; &amp; B">
<!ENTITY source SYSTEM "chapter.txt">
<!NOTATION jpg SYSTEM "image/jpeg">
<!NOTATION gif PUBLIC "gif">
<!ENTITY cover SYSTEM "cover.jpg" NDATA jpg>
]><library><book id="b1">&label;</book><book id="b2" kind="digital"/></library>'''


def record(kind):
    def callback(*args):
        print(kind, args)
    return callback


for width in (len(doc), 13):
    parser = expat.ParserCreate()
    parser.SetBase('/texts/')
    parser.StartDoctypeDeclHandler = record('start')
    parser.EndDoctypeDeclHandler = record('end')
    parser.AttlistDeclHandler = record('attrs')
    parser.ElementDeclHandler = record('model')
    parser.EntityDeclHandler = record('entity')
    parser.NotationDeclHandler = record('notation')
    parser.UnparsedEntityDeclHandler = record('unparsed')
    parser.StartElementHandler = record('element')
    parser.CharacterDataHandler = record('data')
    print(callable(parser.StartDoctypeDeclHandler), callable(parser.EndDoctypeDeclHandler),
          callable(parser.AttlistDeclHandler), callable(parser.ElementDeclHandler),
          callable(parser.EntityDeclHandler), callable(parser.NotationDeclHandler),
          callable(parser.UnparsedEntityDeclHandler))
    parser.specified_attributes = width == 13
    for start in range(0, len(doc), width):
        parser.Parse(doc[start:start + width], False)
    print(parser.Parse(b'', True))

# Expand a parameter entity between declarations, then a general entity
# containing both text and markup, with positions in the original stream.
parser = expat.ParserCreate()
parser.SetParamEntityParsing(expat.XML_PARAM_ENTITY_PARSING_ALWAYS)
parser.ElementDeclHandler = lambda *args: print(parser.CurrentByteIndex, args)
parser.StartElementHandler = lambda *args: print(parser.CurrentByteIndex, args)
parser.CharacterDataHandler = lambda text: print(parser.CurrentByteIndex, text)
parser.Parse('''<!DOCTYPE r [<!ENTITY % element "<!ELEMENT r (b*)>">%element;
<!ENTITY a "foo"><!ENTITY b "&a;<b/>">
<!ATTLIST r a NMTOKENS " a   b ">]><r t="&a;">&b; &#65; &amp;</r>''', True)
