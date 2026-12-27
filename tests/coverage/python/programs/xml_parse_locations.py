# Covers: stdlib.xml.etree.ElementTree.ParseError
# Reads: stdlib.xml.etree.ElementTree.ParseError.end_lineno stdlib.xml.etree.ElementTree.ParseError.end_offset stdlib.xml.etree.ElementTree.ParseError.filename stdlib.xml.etree.ElementTree.ParseError.lineno stdlib.xml.etree.ElementTree.ParseError.msg stdlib.xml.etree.ElementTree.ParseError.offset stdlib.xml.etree.ElementTree.ParseError.print_file_and_line stdlib.xml.etree.ElementTree.ParseError.text
from xml.etree import ElementTree as ET

for source in ('<a>\n</b>', '<root>'):
    try:
        ET.fromstring(source)
    except ET.ParseError as error:
        print(error.msg, error.position, error.text, error.filename)
        print(error.lineno, error.offset, error.end_lineno, error.end_offset, error.print_file_and_line)

for args in ((), ('broken',), ('bad element', ('input.xml', 3, 7, '  <x>')),
             ('invalid', ('dir/item.xml', 2, 3, '<x>', 2, 6))):
    error = ET.ParseError(*args)
    print(error.args, str(error), isinstance(error, SyntaxError))
    print(error.msg, error.text, error.filename, error.lineno, error.offset)
    print(error.end_lineno, error.end_offset, error.print_file_and_line)
