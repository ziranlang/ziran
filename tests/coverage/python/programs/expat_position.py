# Covers: stdlib.xml.parsers.expat
# Reads: stdlib.xml.parsers.expat.XMLParserType.CharacterDataHandler stdlib.xml.parsers.expat.XMLParserType.CommentHandler stdlib.xml.parsers.expat.XMLParserType.CurrentByteIndex stdlib.xml.parsers.expat.XMLParserType.CurrentColumnNumber stdlib.xml.parsers.expat.XMLParserType.CurrentLineNumber stdlib.xml.parsers.expat.XMLParserType.EndCdataSectionHandler stdlib.xml.parsers.expat.XMLParserType.EndElementHandler stdlib.xml.parsers.expat.XMLParserType.EndNamespaceDeclHandler stdlib.xml.parsers.expat.XMLParserType.ErrorByteIndex stdlib.xml.parsers.expat.XMLParserType.ErrorCode stdlib.xml.parsers.expat.XMLParserType.ErrorColumnNumber stdlib.xml.parsers.expat.XMLParserType.ErrorLineNumber stdlib.xml.parsers.expat.XMLParserType.ProcessingInstructionHandler stdlib.xml.parsers.expat.XMLParserType.StartCdataSectionHandler stdlib.xml.parsers.expat.XMLParserType.StartElementHandler stdlib.xml.parsers.expat.XMLParserType.StartNamespaceDeclHandler stdlib.xml.parsers.expat.XMLParserType.XmlDeclHandler stdlib.xml.parsers.expat.XMLParserType.buffer_text stdlib.xml.parsers.expat.XMLParserType.intern stdlib.xml.parsers.expat.XMLParserType.namespace_prefixes stdlib.xml.parsers.expat.XMLParserType.ordered_attributes stdlib.xml.parsers.expat.XMLParserType.specified_attributes
from xml.parsers import expat

parser = expat.ParserCreate(namespace_separator=':')
print(parser.intern, parser.namespace_prefixes, parser.ordered_attributes,
      parser.specified_attributes, parser.buffer_text)
parser.namespace_prefixes = True
parser.ordered_attributes = True
parser.specified_attributes = True
parser.buffer_text = True
events = []
parser.XmlDeclHandler = lambda version, encoding, flag: events.append((version, encoding, flag))
parser.StartNamespaceDeclHandler = lambda prefix, uri: events.append((prefix, uri))
parser.EndNamespaceDeclHandler = lambda prefix: events.append(prefix)
parser.StartElementHandler = lambda name, attrs: events.append((name, attrs))
parser.EndElementHandler = lambda name: events.append(name)
parser.CharacterDataHandler = lambda value: events.append(('data', value))
parser.CommentHandler = lambda value: events.append(('comment', value))
parser.StartCdataSectionHandler = lambda: events.append('begin')
parser.EndCdataSectionHandler = lambda: events.append('end')
parser.ProcessingInstructionHandler = lambda tag, body: events.append((tag, body))
print(callable(parser.XmlDeclHandler), callable(parser.StartNamespaceDeclHandler),
      callable(parser.EndNamespaceDeclHandler), callable(parser.StartElementHandler),
      callable(parser.EndElementHandler), callable(parser.CharacterDataHandler),
      callable(parser.CommentHandler), callable(parser.StartCdataSectionHandler),
      callable(parser.EndCdataSectionHandler), callable(parser.ProcessingInstructionHandler))
parser.Parse('<?xml version="1.0"?>\n<a xmlns:q="file"><q:i id="9">', False)
parser.Parse('<!--note--><?test ready?><![CDATA[done]]></q:i></a>', True)
print(events)
print(parser.CurrentByteIndex, parser.CurrentLineNumber, parser.CurrentColumnNumber)
try:
    bad = expat.ParserCreate()
    bad.Parse('<a x="1" x="2"/>', True)
except expat.ExpatError as error:
    print(error.code, bad.ErrorCode, bad.ErrorLineNumber, bad.ErrorColumnNumber, bad.ErrorByteIndex)
