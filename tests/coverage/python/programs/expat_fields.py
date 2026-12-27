# Covers: stdlib.pyexpat
# Reads: stdlib.pyexpat.XMLParserType.CharacterDataHandler stdlib.pyexpat.XMLParserType.CommentHandler stdlib.pyexpat.XMLParserType.CurrentByteIndex stdlib.pyexpat.XMLParserType.CurrentColumnNumber stdlib.pyexpat.XMLParserType.CurrentLineNumber stdlib.pyexpat.XMLParserType.EndCdataSectionHandler stdlib.pyexpat.XMLParserType.EndElementHandler stdlib.pyexpat.XMLParserType.EndNamespaceDeclHandler stdlib.pyexpat.XMLParserType.ErrorByteIndex stdlib.pyexpat.XMLParserType.ErrorCode stdlib.pyexpat.XMLParserType.ErrorColumnNumber stdlib.pyexpat.XMLParserType.ErrorLineNumber stdlib.pyexpat.XMLParserType.ProcessingInstructionHandler stdlib.pyexpat.XMLParserType.StartCdataSectionHandler stdlib.pyexpat.XMLParserType.StartElementHandler stdlib.pyexpat.XMLParserType.StartNamespaceDeclHandler stdlib.pyexpat.XMLParserType.XmlDeclHandler stdlib.pyexpat.XMLParserType.buffer_text stdlib.pyexpat.XMLParserType.intern stdlib.pyexpat.XMLParserType.namespace_prefixes stdlib.pyexpat.XMLParserType.ordered_attributes stdlib.pyexpat.XMLParserType.specified_attributes
import pyexpat

events = []
parser = pyexpat.ParserCreate(namespace_separator='|')
parser.ordered_attributes = True
parser.specified_attributes = True
parser.namespace_prefixes = True
parser.buffer_text = True
print(parser.ordered_attributes, parser.specified_attributes, parser.namespace_prefixes,
      parser.buffer_text, parser.intern)


def record(kind):
    def append(*args):
        events.append((kind, args))
    return append


parser.XmlDeclHandler = record('xml')
parser.StartNamespaceDeclHandler = record('namespace')
parser.EndNamespaceDeclHandler = record('namespace end')
parser.StartElementHandler = record('start')
parser.EndElementHandler = record('end')
parser.CommentHandler = record('comment')
parser.ProcessingInstructionHandler = record('pi')
parser.CharacterDataHandler = record('text')
parser.StartCdataSectionHandler = record('cdata')
parser.EndCdataSectionHandler = record('cdata end')
print(callable(parser.XmlDeclHandler), callable(parser.CommentHandler),
      callable(parser.StartNamespaceDeclHandler), callable(parser.EndNamespaceDeclHandler),
      callable(parser.StartElementHandler), callable(parser.EndElementHandler),
      callable(parser.CharacterDataHandler), callable(parser.ProcessingInstructionHandler),
      callable(parser.StartCdataSectionHandler), callable(parser.EndCdataSectionHandler))
parser.Parse('<?xml version="1.0"?><doc xmlns:x="urn:a">\n<x:b k="v"><?run now?>', False)
parser.Parse('<!--ok--><![CDATA[a<b]]></x:b></doc>', True)
print(events)
print(parser.CurrentLineNumber, parser.CurrentColumnNumber, parser.CurrentByteIndex)
try:
    parser = pyexpat.ParserCreate()
    parser.Parse('<top>\n  <a></top>', True)
except pyexpat.ExpatError as exc:
    print(exc.code, parser.ErrorCode, parser.ErrorByteIndex, parser.ErrorLineNumber,
          parser.ErrorColumnNumber, pyexpat.ErrorString(parser.ErrorCode))
