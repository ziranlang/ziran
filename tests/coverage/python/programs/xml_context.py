# Covers: stdlib.xml.parsers.expat.ParserCreate
# Calls: stdlib.xml.parsers.expat.XMLParserType.GetBase stdlib.xml.parsers.expat.XMLParserType.GetInputContext stdlib.xml.parsers.expat.XMLParserType.GetReparseDeferralEnabled stdlib.xml.parsers.expat.XMLParserType.Parse stdlib.xml.parsers.expat.XMLParserType.SetBase stdlib.xml.parsers.expat.XMLParserType.SetReparseDeferralEnabled
from xml.parsers import expat

parser = expat.ParserCreate()
print(parser.GetBase(), parser.GetInputContext(), parser.GetReparseDeferralEnabled())
for base in ('', '/folder/α', 42, b'abc', None, 'hi\0'):
    try:
        print(parser.SetBase(base), repr(parser.GetBase()))
    except (ValueError, TypeError) as error:
        print(type(error).__name__, str(error), repr(parser.GetBase()))


def event(*args):
    print(args, parser.GetInputContext(), parser.CurrentByteIndex)


parser.StartElementHandler = event
parser.EndElementHandler = event
parser.CharacterDataHandler = event
parser.CommentHandler = event
parser.ProcessingInstructionHandler = event
for part in [b'<container', b'>', b'body text', b'<more', b'/>']:
    print(parser.Parse(part, False), parser.GetInputContext())
print(parser.SetReparseDeferralEnabled(False), parser.GetReparseDeferralEnabled())
for part in [b'', b'\r', b'\n<\xce\xb1', b'/>abc', b'&amp;d<!--hi--><?test yes?></container>']:
    print(parser.Parse(part, False), parser.GetInputContext())
print(parser.SetReparseDeferralEnabled(1), parser.GetReparseDeferralEnabled())
print(parser.Parse(b'', True), parser.GetInputContext())
