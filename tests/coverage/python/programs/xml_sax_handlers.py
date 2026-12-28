# Covers: stdlib.xml.sax
import io
from importlib import import_module
from xml import sax
from xml.sax import handler
from xml.sax.expatreader import ExpatParser
from xml.sax.saxutils import XMLGenerator, quoteattr, unescape, escape
from xml.sax.xmlreader import XMLReader


class Lexical(handler.LexicalHandler):
    def comment(self, value):
        print('comment', value)

    def startCDATA(self):
        print('start-cdata')

    def endCDATA(self):
        print('end-cdata')


class Position(handler.ContentHandler):
    def startElement(self, name, attrs):
        print(name, self._locator.getLineNumber(), self._locator.getColumnNumber())

    def characters(self, data):
        print(repr(data))


print(import_module('xml.sax') is sax)
reader = sax.make_parser()
print(isinstance(reader, ExpatParser), isinstance(reader, XMLReader))
reader.setProperty(handler.property_lexical_handler, Lexical())
reader.setContentHandler(Position())
reader.parse(io.StringIO('<tag>\n<!--c--><b/><![CDATA[test]]></tag>'))
for feature in handler.all_features + ['unknown']:
    try:
        print(feature, reader.getFeature(feature))
        reader.setFeature(feature, True)
    except sax.SAXException as error:
        print(type(error).__name__, str(error))
print(quoteattr('"\'&\t\n'), unescape('&amp;lt;'), escape('<&>'))
for out in (io.StringIO(), io.BytesIO()):
    sax.parseString('<r a="&amp;"><child/>caféπ</r>', XMLGenerator(out, 'utf-8', True))
    print(out.getvalue())
