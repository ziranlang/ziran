# Covers: stdlib.xml stdlib.xml.etree.ElementTree.ParseError
from xml.etree.ElementTree import XML, ParseError

for data in ['', '<a>', '<a></b>', '<p>\n <b></p>', '<a/><b/>','<x a="a" a="b"/>', '<r>&missing;</r>', '<p:r/>', '<a', '<x>abc\x00</x>']:
    try:
        XML(data)
    except ParseError as e:
        print(e.code, e.position, str(e))
