# Covers: stdlib.pyexpat.ParserCreate
# Calls: stdlib.pyexpat.XMLParserType.GetBase stdlib.pyexpat.XMLParserType.GetInputContext stdlib.pyexpat.XMLParserType.GetReparseDeferralEnabled stdlib.pyexpat.XMLParserType.Parse stdlib.pyexpat.XMLParserType.SetBase stdlib.pyexpat.XMLParserType.SetReparseDeferralEnabled
import pyexpat

parser = pyexpat.ParserCreate()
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
