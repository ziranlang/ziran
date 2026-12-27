# Covers: stdlib._markupbase
import _markupbase


class Parser(_markupbase.ParserBase):
    def handle_decl(self, text):
        self.events.append(('decl', text))

    def handle_comment(self, text):
        self.events.append(('comment', text))

    def unknown_decl(self, text):
        self.events.append(('other', text))


try:
    _markupbase.ParserBase()
except RuntimeError as error:
    print(str(error))
parser = Parser()
parser.reset()
parser.rawdata = 'a\nbc\nφ😀d'
for i, j in [(0, 1), (1, 2), (2, 6), (6, 8), (8, 3)]:
    print(parser.updatepos(i, j), parser.getpos())
for text in ('<!>', '<!', '<!-', '<!--hi--  >', '<!--incomplete', '<![if IE]>',
             '<![endif]>', '<![CDATA[α > β] ]  >', '<![TEMP [content', '<![what]>',
             '<!DOCTYPE html>', '<!x-TEST name "str>ing">', '<!name a', '<!doctype root "',
             '<!DOCTYPE doc SYSTEM "my.dtd" [\n<!--internal-->\n<!ELEMENT doc ANY>\n'
             '<!ENTITY % ref "text">%ref;<!NOTATION t SYSTEM "url">\n'
             '<!ATTLIST doc key (a|b) "b" id ID #IMPLIED>\n] >rest',
             '<!doctype doc [<!ENTITY x "y', '<!doctype doc [\n<!bogus x>]>',
             '<!doctype doc [\n<?bad>]>', '<!doctype doc [] x>', '<!doctype doc [#]>',
             '<!ATTLIST a [x]>', '<!foo [x]>', '<!x !>', '<!42>'):
    parser.reset()
    parser.events = []
    parser.rawdata = '..' + text
    try:
        print(parser.parse_declaration(2), parser.events, parser.getpos())
    except AssertionError as error:
        print(str(error), parser.getpos())
parser.events = []
parser.rawdata = '<!--start--><![IGNORE[rest]]>'
print(parser.parse_comment(0, report=False), parser.parse_marked_section(12, report=False), parser.events)
print(parser.parse_comment(0), parser.parse_marked_section(12), parser.events)
for declaration in ('<!DOCTYPE a [<!ELEMENT a EMPTY><!ATTLIST a b CDATA #REQUIRED>]>',
                    '<!DOCTYPE q [<!ENTITY % x "a>b">%x;<!--z--><!NOTATION m PUBLIC "y">]>',
                    '<![RCDATA[abc]]>', '<![else]>'):
    parser.events = []
    stops = []
    for n in range(2, len(declaration) + 1):
        parser.rawdata = declaration[:n]
        try:
            stops.append(parser.parse_declaration(0))
        except AssertionError as error:
            print(n, str(error))
    print(len(stops), stops.count(-1), stops[-1], parser.events)
