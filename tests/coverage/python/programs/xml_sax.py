# Covers: stdlib.xml.sax
import io
import xml.sax
from xml import sax
from xml.sax import ContentHandler, InputSource, SAXParseException
from xml.sax.handler import feature_namespaces


class Log(ContentHandler):
    def startDocument(self):
        print('start')

    def endDocument(self):
        print('done')

    def startElement(self, name, attrs):
        print('open', name, attrs.getLength(), attrs.getNames(), attrs.copy().items())

    def endElement(self, name):
        print('close', name)

    def characters(self, text):
        print('text', repr(text))

    def processingInstruction(self, name, data):
        print('pi', name, data)

    def startPrefixMapping(self, prefix, uri):
        print('prefix', prefix, uri)

    def endPrefixMapping(self, prefix):
        print('end-prefix', prefix)

    def startElementNS(self, name, qname, attrs):
        print('ns', name, qname, attrs.getNames(), attrs.getQNames())
        for key in attrs.getQNames():
            print(key, attrs.getNameByQName(key), attrs.getValueByQName(key))

    def endElementNS(self, name, qname):
        print('end-ns', name, qname)


print(sax is xml.sax, sax.ContentHandler is ContentHandler)
sax.parseString('<?p data?><root lang="es">café<![CDATA[<>]]><a/></root>', Log())
sax.parseString(b'<b id="7">ab&amp;cd</b>', Log())
reader = sax.make_parser()
reader.setContentHandler(Log())
reader.setFeature(feature_namespaces, True)
print(reader.getFeature(feature_namespaces))
reader.feed('<r xmlns:p="urn:t"><p:')
reader.feed('child p:key="1" plain="2"/></r>')
reader.close()
source = InputSource('broken.xml')
stream = io.BytesIO(b'<root>\n</bad>')
source.setByteStream(stream)
try:
    sax.parse(source, Log())
except SAXParseException as error:
    print(str(error), error.getLineNumber(), error.getColumnNumber(), error.getSystemId())
    print(error.getMessage(), error.getException().code, stream.closed)
