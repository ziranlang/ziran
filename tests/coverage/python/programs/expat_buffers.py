# Covers: stdlib.pyexpat.ParserCreate
# Reads: stdlib.pyexpat.XMLParserType.buffer_size stdlib.pyexpat.XMLParserType.buffer_used
import pyexpat

parser = pyexpat.ParserCreate()
print(parser.buffer_size, parser.buffer_used, parser.buffer_text)
for size in (0, -3, 'x', 1.5, 2**40, 4, 8):
    try:
        parser.buffer_size = size
    except (ValueError, TypeError, OverflowError) as error:
        print(type(error).__name__, str(error))
    print(parser.buffer_size, parser.buffer_used, parser.buffer_text)
for size in (1, 4, 8, 40):
    parser = pyexpat.ParserCreate()
    parser.buffer_text = True
    parser.buffer_size = size

    def capture(text):
        print(repr(text), parser.buffer_size, parser.buffer_used)

    parser.CharacterDataHandler = capture
    parser.Parse('<a>a&amp;b&lt;d\nπ\nabcde<z/>f&#65;g</a>', True)
    print(parser.buffer_used)
parser = pyexpat.ParserCreate()
try:
    parser.buffer_used = 0
except AttributeError as error:
    print(type(error).__name__, str(error))
for value in (True, False, 1, 0):
    parser.buffer_text = value
    print(parser.buffer_text, parser.buffer_size, parser.buffer_used)
