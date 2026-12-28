# Covers: stdlib.xml.sax
import io
import xml.sax as sax
from xml.sax.handler import feature_external_ges, feature_namespaces


class Events(sax.ContentHandler):
    def __init__(self):
        super().__init__()
        self.events = []

    def startElement(self, name, attrs):
        self.events.append(('start', name, attrs.items()))

    def characters(self, text):
        self.events.append(('text', text))

    def endElement(self, name):
        self.events.append(('end', name))


class Reject(sax.ContentHandler):
    def startElement(self, name, attrs):
        raise ValueError('bad tag')


# Split the UTF-8 bytes at every offset, including inside multibyte characters.
document = '<a b="é">π</a>'.encode()
for split in range(len(document) + 1):
    events = Events()
    reader = sax.make_parser()
    reader.setContentHandler(events)
    reader.feed(document[:split])
    reader.feed(document[split:])
    reader.close()
    print(split, events.events)

reader = sax.make_parser()
print(reader.getFeature(feature_external_ges))
events = Events()
reader.setContentHandler(events)
reader.parse(io.BytesIO(b'<!DOCTYPE doc [<!ENTITY ext SYSTEM "nonexistent.xml">]><doc>&ext;</doc>'))
print('external', events.events)
reader.setContentHandler(Reject())
stream = io.StringIO('<bad/>')
try:
    reader.parse(stream)
except ValueError as error:
    print(str(error), stream.closed)
reader.setContentHandler(sax.ContentHandler())
for text in ('<a>', '<bad></no>', '<a>&missing;</a>', ''):
    stream = io.StringIO(text)
    try:
        reader.parse(stream)
    except sax.SAXParseException as error:
        print(str(error), error.getException().code, stream.closed)
reader.reset()
reader.feed('<r>')
reader.flush()
try:
    reader.setFeature(feature_namespaces, True)
except sax.SAXException as error:
    print(type(error).__name__, str(error))
reader.feed('</r>')
reader.close()
