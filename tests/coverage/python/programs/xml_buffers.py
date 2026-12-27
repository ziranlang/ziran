# Covers: stdlib.xml.parsers.expat.ParserCreate
# Reads: stdlib.xml.parsers.expat.XMLParserType.buffer_size stdlib.xml.parsers.expat.XMLParserType.buffer_used
from xml.parsers import expat

parser = expat.ParserCreate()
print(parser.buffer_size, parser.buffer_used, parser.buffer_text)
for size in (0, -3, 'x', 1.5, 2**40, 4, 8):
    try:
        parser.buffer_size = size
    except (ValueError, TypeError, OverflowError) as error:
        print(type(error).__name__, str(error))
    print(parser.buffer_size, parser.buffer_used, parser.buffer_text)
for size in (1, 4, 8, 40):
    parser = expat.ParserCreate()
    parser.buffer_text = True
    parser.buffer_size = size

    def capture(text):
        print(repr(text), parser.buffer_size, parser.buffer_used)

    parser.CharacterDataHandler = capture
    parser.Parse('<a>a&amp;b&lt;d\nπ\nabcde<z/>f&#65;g</a>', True)
    print(parser.buffer_used)
for size in (1, 5, 8192):
    parser = expat.ParserCreate()
    parser.buffer_text = True
    parser.buffer_size = size

    def record(text):
        print(repr(text), parser.buffer_used, parser.CurrentByteIndex, parser.GetInputContext())

    parser.CharacterDataHandler = record
    parser.Parse('<r>a&amp;bc<!--z-->d<?do io?>e<b/>f</r>', True)
